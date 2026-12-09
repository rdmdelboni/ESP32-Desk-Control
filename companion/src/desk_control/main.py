from __future__ import annotations

import json
import logging
import os
import signal
import sqlite3
import sys
import threading
import time
import unicodedata
from datetime import datetime
from pathlib import Path
from typing import Any

from .ai_service import TRANS_SHORT_LABEL, AiService, AiServiceError
from .audio_vis import AudioVisualizer
from .config import AppConfig
from .serial_bridge import SerialBridge
from .windows_ctrl import WindowsController

logging.basicConfig(
    level=logging.INFO,
    format="%(asctime)s [%(levelname)s] %(name)s: %(message)s",
    datefmt="%H:%M:%S",
)
logger = logging.getLogger("desk_control")


def _default_handy_db_path() -> Path:
    appdata = os.getenv("APPDATA")
    if appdata:
        return Path(appdata) / "com.pais.handy" / "history.db"
    return Path.home() / "AppData" / "Roaming" / "com.pais.handy" / "history.db"


def _to_tft_ascii(text: str, limit: int = 200) -> str:
    """Converte texto arbitrario para ASCII compacto legivel na fonte do TFT."""
    normalized = unicodedata.normalize("NFKD", text)
    ascii_text = normalized.encode("ascii", "ignore").decode("ascii")
    compact = " ".join(ascii_text.split())
    return compact[:limit]


class DeskControlApp:
    """Orquestrador principal entre ESP32, Windows e servicos de IA."""

    def __init__(
        self,
        config: AppConfig,
        win: WindowsController | None = None,
        ai: AiService | None = None,
        visualizer: AudioVisualizer | Any | None = None,
        handy_db_path: Path | None = None,
    ) -> None:
        self.config = config
        self.win = win or WindowsController(audio_outputs=config.audio_outputs, app_urls=config.app_urls)
        self.ai = ai or AiService(config)

        # Estado mutavel em tempo de execucao (alteravel via menu K0 do ESP32)
        self.ai_model = config.ai_model
        self.trans_dir = config.trans_dir
        self.ai_paste = False  # Qualquer resultado da IA so e colado manualmente via B6
        self.meeting_app = config.meeting_app
        self.agent_target = config.agent_target
        self.current_page: int = 1

        self.bridge = SerialBridge(
            port=config.serial_port,
            baudrate=config.baudrate,
            on_message=self.handle_message,
            on_connect=self.sync_all,
        )
        self.visualizer = visualizer or AudioVisualizer(send_fn=self.bridge.send)
        self._stop = threading.Event()
        self._last_state: dict[str, Any] = {}
        self._ai_lock = threading.Lock()
        self._handy_lock = threading.Lock()
        self._handy_db_path = handy_db_path if handy_db_path is not None else _default_handy_db_path()
        self._last_p3_text: str = ""
        self._last_p3_src: str = "ai"
        self._p3_selected_text: str = ""
        self._ptt_clip_before: str = ""
        self._ptt_watch_gen: int = 0
        latest_id, latest_txt = self._read_latest_handy_entry()
        self._last_handy_id: int = latest_id
        self._last_handy_text: str = latest_txt

    def build_state_payload(self) -> dict[str, Any]:
        vol, audio_muted, mic_muted, audio_label = self.win.get_audio_state()
        kbd = self.win.get_keyboard_layout()
        return {
            "t": "state",
            "vol": vol,
            "mute": audio_muted,
            "mic_mute": mic_muted,
            "kbd": kbd,
            "audio": audio_label,
            "time": datetime.now().strftime("%H:%M"),
            "ai_model": self.ai_model,
            "trans_dir": self.trans_dir,
            "ai_paste": self.ai_paste,
            "meeting_app": self.meeting_app,
            "agent_target": self.agent_target,
        }

    def sync_all(self) -> None:
        state = self.build_state_payload()
        self._last_state = state
        self.bridge.send({**state, "sync": True})
        if self.config.prompts:
            self.bridge.send({"t": "prompts", "items": [p.label for p in self.config.prompts[:8]]})
        if self._last_p3_text:
            self.bridge.send({
                "t": "ai_text",
                "src": self._last_p3_src,
                "text": _to_tft_ascii(self._last_p3_text),
            })
        self.visualizer.set_active(self.current_page == 1)

    def _read_latest_handy_entry(self) -> tuple[int, str]:
        if not self._handy_db_path.exists():
            return (0, "")
        conn: sqlite3.Connection | None = None
        try:
            conn = sqlite3.connect(f"file:{self._handy_db_path}?mode=ro", uri=True, timeout=0.4)
            row = conn.execute(
                "SELECT id, COALESCE(NULLIF(TRIM(post_processed_text), ''), transcription_text) "
                "FROM transcription_history ORDER BY id DESC LIMIT 1"
            ).fetchone()
            if row and row[1]:
                return (int(row[0]), str(row[1]).strip())
        except Exception as exc:
            logger.debug("Falha lendo history.db do Handy: %s", exc)
        finally:
            if conn is not None:
                try:
                    conn.close()
                except Exception:
                    pass
        return (0, "")

    def _poll_handy_history(self) -> bool:
        with self._handy_lock:
            row_id, text = self._read_latest_handy_entry()
            if row_id <= 0 or not text:
                return False
            if row_id > self._last_handy_id or (row_id == self._last_handy_id and text != self._last_handy_text):
                self._last_handy_id = row_id
                self._last_handy_text = text
                self._publish_p3_text(text, "dict")
                return True
            return False

    def _publish_p3_text(self, text: str, src: str) -> None:
        self._last_p3_text = text
        self._last_p3_src = src
        self._p3_selected_text = ""
        preview = _to_tft_ascii(text)
        logger.info("TFT P3 (%s): %s", src, preview[:80])
        self.bridge.send({"t": "ai_text", "src": src, "text": preview})

    def _watch_handy_dictation(self, gen: int, before_clip: str) -> None:
        # Observa tanto o history.db do Handy quanto mudancas breves no clipboard por ate ~6s
        clip_captured = False
        for _ in range(40):
            if self._stop.wait(0.15) or gen != self._ptt_watch_gen:
                return
            if self._poll_handy_history():
                return
            if not clip_captured:
                clip = self.win.get_clipboard_text()
                if isinstance(clip, str) and clip.strip() and clip != before_clip:
                    self._publish_p3_text(clip, "dict")
                    clip_captured = True

    def send_toast(self, msg: str, level: str = "info") -> None:
        self.bridge.send({"t": "toast", "msg": msg[:38], "level": level})

    def handle_message(self, msg: dict[str, Any]) -> None:
        msg_type = msg.get("t")
        logger.info("ESP32 -> PC: %s", msg)
        if msg_type == "hello":
            logger.info("Handshake recebido do ESP32 (fw=%s)", msg.get("fw"))
            if "page" in msg:
                self.current_page = int(msg["page"])
            self.sync_all()
            return

        if msg_type == "page":
            self.current_page = int(msg.get("page", 1))
            self.visualizer.set_active(self.current_page == 1)
            return

        if msg_type == "enc":
            delta = int(msg.get("delta", 0))
            if delta != 0:
                vol, muted = self.win.adjust_volume(delta, self.config.volume_step)
                self._last_state["vol"] = vol
                self._last_state["mute"] = muted
                self.bridge.send({"t": "state", "vol": vol, "mute": muted})
            return

        if msg_type == "enc_btn" and msg.get("ev") == "click":
            vol, muted = self.win.toggle_audio_mute()
            self._last_state["vol"] = vol
            self._last_state["mute"] = muted
            self.bridge.send({"t": "state", "vol": vol, "mute": muted})
            return

        if msg_type == "btn":
            self._handle_button(
                page=int(msg.get("page", 1)),
                btn_id=int(msg.get("id", 0)),
                ev=str(msg.get("ev", "click")),
            )
            return

        if msg_type == "opt":
            self._handle_option(str(msg.get("key", "")), msg.get("val"))
            return

        if msg_type == "prompt":
            idx = int(msg.get("idx", -1))
            if 0 <= idx < len(self.config.prompts):
                prompt = self.config.prompts[idx]
                self.win.copy_or_paste_text(prompt.text, paste=True)
                self.send_toast(f"Prompt: {prompt.label}", "ok")
            return

        if msg_type == "agent":
            action = str(msg.get("action", ""))
            if action in ("focus_antigravity", "focus_deepseek", "focus_claude"):
                self.agent_target = action.removeprefix("focus_")
                self.bridge.send({"t": "state", "agent_target": self.agent_target})
            feedback = self.win.send_agent_command(action)
            self.send_toast(feedback, "info")
            return

        if msg_type == "pomo":
            phase = str(msg.get("phase", "work"))
            logger.info("Pomodoro finalizado (%s)", phase)
            return

        if msg_type == "p3_sel":
            if bool(msg.get("active", False)):
                self._p3_selected_text = str(msg.get("text", ""))
                logger.info("Selecao P3 ativa (%d chars)", len(self._p3_selected_text))
            else:
                self._p3_selected_text = ""
                logger.info("Selecao P3 limpa")
            return

    def _handle_button(self, page: int, btn_id: int, ev: str) -> None:
        # Botao 1 em P2..P3: Ditado por voz Handy (Push-to-Talk)
        if btn_id == 1 and page in (2, 3):
            if ev == "down":
                clip_before = self.win.get_clipboard_text()
                self._ptt_clip_before = clip_before if isinstance(clip_before, str) else ""
                self.win.handy_ptt_down(self.config.handy_hotkey)
                self.bridge.send({"t": "ptt", "active": True})
            elif ev == "up":
                self.win.handy_ptt_up()
                self.bridge.send({"t": "ptt", "active": False})
                self._ptt_watch_gen += 1
                gen = self._ptt_watch_gen
                threading.Thread(
                    target=self._watch_handy_dictation,
                    args=(gen, self._ptt_clip_before),
                    name="handy-watch",
                    daemon=True,
                ).start()
            return

        # --- PAGINA 1: Som & Visualizador ---
        if page == 1:
            if btn_id == 1:
                mic_muted = self.win.toggle_mic_mute()
                self.bridge.send({"t": "state", "mic_mute": mic_muted})
                self.send_toast("Mic MUTADO" if mic_muted else "Mic ATIVO", "warn" if mic_muted else "ok")
            elif btn_id == 2 and ev != "long":
                out_name = self.win.cycle_audio_output()
                self.visualizer.notify_device_changed()
                self.bridge.send({"t": "state", "audio": out_name})
                self.send_toast(f"Audio: {out_name}", "info")
            elif btn_id == 3:
                self.win.media_play_pause()
                self.send_toast("Play / Pause", "info")
            elif btn_id == 4:
                self.win.media_next()
                self.send_toast("Proxima faixa", "info")
            elif btn_id == 5:
                self.win.media_previous()
                self.send_toast("Faixa anterior", "info")
            return

        # --- PAGINA 2: Dia a Dia & Reunioes ---
        if page == 2:
            if btn_id == 2:
                app = self.win.meeting_toggle_hand(self.meeting_app)
                self.send_toast(f"Hand ({app})", "info")
            elif btn_id == 3:
                mic_muted = self.win.toggle_mic_mute()
                self.bridge.send({"t": "state", "mic_mute": mic_muted})
                self.send_toast("Mic MUTADO" if mic_muted else "Mic ATIVO", "warn" if mic_muted else "ok")
            elif btn_id == 4:
                out_name = self.win.cycle_audio_output()
                self.visualizer.notify_device_changed()
                self.bridge.send({"t": "state", "audio": out_name})
                self.send_toast(f"Audio: {out_name}", "info")
            elif btn_id == 5:
                if ev == "long":
                    self.win.open_clipboard_history()
                    self.send_toast("Clipboard (Win+V)", "info")
                else:
                    self.win.snip_screen()
                    self.send_toast("Recorte de tela", "info")
            elif btn_id == 6:
                if ev == "long":
                    self.win.lock_pc()
                else:
                    app = self.win.meeting_toggle_camera(self.meeting_app)
                    self.send_toast(f"Camera ({app})", "info")
            return

        # --- PAGINA 3: Assistente de IA ---
        if page == 3:
            if btn_id == 2:
                self._launch_ai_task("revise", f"Revisando ({self.ai_model})...")
            elif btn_id == 3:
                lbl = TRANS_SHORT_LABEL.get(self.trans_dir, self.trans_dir)
                self._launch_ai_task("translate", f"Traduzindo {lbl}...")
            elif btn_id == 4:
                self._launch_ai_task("explain", f"Explicando ({self.ai_model})...")
            elif btn_id == 6:
                text_to_use = self._p3_selected_text if self._p3_selected_text else self._last_p3_text
                if not text_to_use:
                    clip = self.win.get_clipboard_text()
                    if isinstance(clip, str) and clip.strip():
                        text_to_use = clip
                        self._publish_p3_text(clip, "dict")
                if text_to_use.strip():
                    if ev == "long":
                        self.win.copy_or_paste_text(text_to_use, paste=False)
                        time.sleep(0.06)
                        self.win.open_clipboard_history()
                        self.send_toast("Copiado + Win+V!", "ok")
                    else:
                        self.win.copy_or_paste_text(text_to_use, paste=True)
                        self.send_toast("Trecho colado!" if self._p3_selected_text else "Texto colado!", "ok")
                elif ev == "long":
                    self.win.open_clipboard_history()
                    self.send_toast("Clipboard (Win+V)", "info")
                else:
                    self.send_toast("Sem texto p/ colar", "warn")
            return

        # --- PAGINA 4 (Pomodoro) e PAGINA 5 (Jogos locais no ESP32) ---
        if page in (4, 5):
            logger.debug("Botao P%s-%s (%s) reservado ao modo local", page, btn_id, ev)
            return

    def _handle_option(self, key: str, val: Any) -> None:
        if key == "kbd_layout":
            new_layout = self.win.toggle_keyboard_layout()
            self.bridge.send({"t": "state", "kbd": new_layout})
            self.send_toast(f"Teclado: {new_layout}", "ok")
        elif key == "meeting_app" and isinstance(val, str):
            self.meeting_app = val
            self.send_toast(f"Reuniao: {val.capitalize()}", "info")
        elif key == "ai_model" and isinstance(val, str):
            self.ai_model = val
            self.send_toast(f"IA: {val.capitalize()}", "info")
        elif key == "trans_dir" and isinstance(val, str):
            self.trans_dir = val
            lbl = TRANS_SHORT_LABEL.get(val, val)
            self.send_toast(f"Traducao: {lbl}", "info")
        elif key == "ai_paste":
            self.ai_paste = False
            self.bridge.send({"t": "state", "ai_paste": False})
            self.send_toast("Pos-IA: use B6 para colar", "info")
        elif key == "agent_target" and isinstance(val, str):
            self.agent_target = val
            self.send_toast(f"Botao 6: {val.capitalize()}", "info")

    def _launch_ai_task(self, task: str, busy_msg: str) -> None:
        if not self._ai_lock.acquire(blocking=False):
            self.send_toast("IA ja em andamento", "warn")
            return

        def worker() -> None:
            try:
                self.bridge.send({"t": "ai", "status": "busy", "msg": busy_msg[:38]})
                if self._p3_selected_text.strip():
                    source_text = self._p3_selected_text
                else:
                    selected = self.win.grab_selected_text()
                    source_text = selected if selected.strip() else self._last_p3_text
                if not source_text.strip():
                    self.bridge.send({"t": "ai", "status": "error", "msg": "Selecione um texto!"})
                    return

                result = self.ai.run(
                    task=task,
                    text=source_text,
                    model_provider=self.ai_model,
                    trans_dir=self.trans_dir,
                )
                self._publish_p3_text(result, "ai")
                time.sleep(0.025)
                # Resultados da IA nunca sao colados automaticamente; apenas exibidos no TFT para B6
                self.bridge.send({"t": "ai", "status": "done", "msg": "IA pronta! (B6: Colar)"})
            except AiServiceError as exc:
                self.bridge.send({"t": "ai", "status": "error", "msg": str(exc)[:38]})
            except Exception as exc:
                logger.exception("Falha na chamada de IA: %s", exc)
                self.bridge.send({"t": "ai", "status": "error", "msg": "Erro API IA"})
            finally:
                self._ai_lock.release()

        threading.Thread(target=worker, name=f"ai-{task}", daemon=True).start()

    def run_forever(self) -> None:
        logger.info("Iniciando ESP32 Desk Control Companion...")
        logger.info(
            "Handy PTT hotkey: %s | Modelo IA: %s | Traducao: %s",
            "+".join(self.config.handy_hotkey),
            self.ai_model,
            self.trans_dir,
        )
        self.bridge.start()
        self.visualizer.start()
        self._warn_if_handy_blocks_sendinput()

        try:
            tick = 0
            while not self._stop.is_set():
                if self.bridge.is_connected:
                    self._poll_handy_history()
                    if (tick % 3) == 0:
                        state = self.build_state_payload()
                        if state != self._last_state:
                            self._last_state = state
                            self.bridge.send(state)
                else:
                    self.visualizer.set_active(False)
                tick += 1
                self._stop.wait(0.35)
        finally:
            self.visualizer.stop()
            self.bridge.stop()
            logger.info("Companion encerrado.")

    def _warn_if_handy_blocks_sendinput(self) -> None:
        settings_path = self._handy_db_path.parent / "settings_store.json"
        if not settings_path.exists():
            return
        try:
            raw = json.loads(settings_path.read_text(encoding="utf-8"))
            impl = raw.get("settings", {}).get("keyboard_implementation")
            if impl == "handy_keys":
                logger.warning(
                    "Handy esta configurado com keyboard_implementation='handy_keys', que ignora atalhos "
                    "simulados (SendInput). Mude para 'tauri' nas configuracoes avancadas do Handy."
                )
        except Exception:
            pass

    def stop(self) -> None:
        self._stop.set()


def main() -> None:
    base_dir = Path.cwd()
    cfg = AppConfig.load(base_dir)
    app = DeskControlApp(cfg)

    def _sig_handler(_signum: int, _frame: Any) -> None:
        app.stop()

    signal.signal(signal.SIGINT, _sig_handler)
    if hasattr(signal, "SIGTERM"):
        signal.signal(signal.SIGTERM, _sig_handler)

    app.run_forever()


if __name__ == "__main__":
    main()

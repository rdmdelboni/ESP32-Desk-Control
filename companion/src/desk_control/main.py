from __future__ import annotations

import logging
import signal
import sys
import threading
import time
from datetime import datetime
from pathlib import Path
from typing import Any

from .ai_service import TRANS_SHORT_LABEL, AiService, AiServiceError
from .config import AppConfig
from .serial_bridge import SerialBridge
from .windows_ctrl import WindowsController

logging.basicConfig(
    level=logging.INFO,
    format="%(asctime)s [%(levelname)s] %(name)s: %(message)s",
    datefmt="%H:%M:%S",
)
logger = logging.getLogger("desk_control")


class DeskControlApp:
    """Orquestrador principal entre ESP32, Windows e servicos de IA."""

    def __init__(self, config: AppConfig, win: WindowsController | None = None, ai: AiService | None = None) -> None:
        self.config = config
        self.win = win or WindowsController(audio_outputs=config.audio_outputs, app_urls=config.app_urls)
        self.ai = ai or AiService(config)

        # Estado mutavel em tempo de execucao (alteravel via menu K0 do ESP32)
        self.ai_model = config.ai_model
        self.trans_dir = config.trans_dir
        self.ai_paste = config.ai_paste
        self.meeting_app = config.meeting_app
        self.agent_target = config.agent_target

        self.bridge = SerialBridge(
            port=config.serial_port,
            baudrate=config.baudrate,
            on_message=self.handle_message,
            on_connect=self.sync_all,
        )
        self._stop = threading.Event()
        self._last_state: dict[str, Any] = {}
        self._ai_lock = threading.Lock()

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
        self.bridge.send(state)
        if self.config.prompts:
            self.bridge.send({"t": "prompts", "items": [p.label for p in self.config.prompts[:8]]})

    def send_toast(self, msg: str, level: str = "info") -> None:
        self.bridge.send({"t": "toast", "msg": msg[:38], "level": level})

    def handle_message(self, msg: dict[str, Any]) -> None:
        msg_type = msg.get("t")
        logger.info("ESP32 -> PC: %s", msg)
        if msg_type == "hello":
            logger.info("Handshake recebido do ESP32 (fw=%s)", msg.get("fw"))
            self.sync_all()
            return

        if msg_type == "enc":
            delta = int(msg.get("delta", 0))
            if delta != 0:
                vol, muted = self.win.adjust_volume(delta, self.config.volume_step)
                self.bridge.send({"t": "state", "vol": vol, "mute": muted})
            return

        if msg_type == "enc_btn" and msg.get("ev") == "click":
            vol, muted = self.win.toggle_audio_mute()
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

    def _handle_button(self, page: int, btn_id: int, ev: str) -> None:
        # Botao 1 fixo em TODAS as paginas: Ditado por voz Handy (Push-to-Talk)
        if btn_id == 1:
            if ev == "down":
                self.win.handy_ptt_down(self.config.handy_hotkey)
                self.bridge.send({"t": "ptt", "active": True})
            elif ev == "up":
                self.win.handy_ptt_up()
                self.bridge.send({"t": "ptt", "active": False})
            return

        # --- PAGINA 1: Dia a Dia & Reunioes ---
        if page == 1:
            if btn_id == 2:
                app = self.win.meeting_toggle_hand(self.meeting_app)
                self.send_toast(f"Hand ({app})", "info")
            elif btn_id == 3:
                mic_muted = self.win.toggle_mic_mute()
                self.bridge.send({"t": "state", "mic_mute": mic_muted})
                self.send_toast("Mic MUTADO" if mic_muted else "Mic ATIVO", "warn" if mic_muted else "ok")
            elif btn_id == 4:
                out_name = self.win.cycle_audio_output()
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

        # --- PAGINA 2: Assistente de IA ---
        if page == 2:
            if btn_id == 2:
                self._launch_ai_task("revise", f"Revisando ({self.ai_model})...")
            elif btn_id == 3:
                lbl = TRANS_SHORT_LABEL.get(self.trans_dir, self.trans_dir)
                self._launch_ai_task("translate", f"Traduzindo {lbl}...")
            elif btn_id == 4:
                self._launch_ai_task("explain", f"Explicando ({self.ai_model})...")
            elif btn_id == 6:
                feedback = self.win.focus_ai_app(self.agent_target)
                self.send_toast(feedback, "info")
            return

        # --- PAGINA 3: Foco & Midia ---
        if page == 3:
            if btn_id == 3:
                self.win.media_play_pause()
                self.send_toast("Play / Pause", "info")
            elif btn_id == 4:
                if ev == "long":
                    self.win.switch_desktop("prev")
                    self.send_toast("Desktop anterior", "info")
                else:
                    self.win.media_previous()
                    self.send_toast("Faixa anterior", "info")
            elif btn_id == 5:
                if ev == "long":
                    self.win.switch_desktop("next")
                    self.send_toast("Proximo desktop", "info")
                else:
                    self.win.media_next()
                    self.send_toast("Proxima faixa", "info")
            elif btn_id == 6:
                if ev == "long":
                    self.win.open_task_view()
                    self.send_toast("Todas Janelas", "info")
                else:
                    self.win.switch_window()
                    self.send_toast("Alt + Tab", "info")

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
            self.ai_paste = bool(val)
            self.send_toast("Pos-IA: Colar" if self.ai_paste else "Pos-IA: Copiar", "info")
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
                selected = self.win.grab_selected_text()
                if not selected.strip():
                    self.bridge.send({"t": "ai", "status": "error", "msg": "Selecione um texto!"})
                    return

                result = self.ai.run(
                    task=task,
                    text=selected,
                    model_provider=self.ai_model,
                    trans_dir=self.trans_dir,
                )
                # Para "explain" sempre copia para nao sobrescrever codigo do usuario acidentalmente
                should_paste = self.ai_paste and (task != "explain")
                self.win.copy_or_paste_text(result, paste=should_paste)
                done_msg = "IA pronta! (Colado)" if should_paste else "IA pronta! (Copiado)"
                self.bridge.send({"t": "ai", "status": "done", "msg": done_msg})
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

        try:
            while not self._stop.is_set():
                if self.bridge.is_connected:
                    state = self.build_state_payload()
                    if state != self._last_state:
                        self._last_state = state
                        self.bridge.send(state)
                self._stop.wait(1.0)
        finally:
            self.bridge.stop()
            logger.info("Companion encerrado.")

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

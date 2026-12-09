from __future__ import annotations

import sqlite3
from pathlib import Path
from unittest.mock import MagicMock

import numpy as np
import pytest

from desk_control.ai_service import TRANSLATION_DIRECTIONS, AiService, AiServiceError
from desk_control.audio_vis import compute_spectrum_frame, encode_bands_hex
from desk_control.config import AppConfig
from desk_control.main import DeskControlApp
from desk_control.windows_ctrl import parse_hotkey


def test_load_example_config() -> None:
    companion_dir = Path(__file__).resolve().parents[1]
    cfg = AppConfig.load(companion_dir)
    assert cfg.baudrate == 115200
    assert cfg.ai_model == "deepseek"
    assert cfg.deepseek_model == "deepseek-chat"
    assert isinstance(cfg.handy_hotkey, list) and len(cfg.handy_hotkey) >= 1
    assert len(cfg.prompts) == 6
    assert cfg.trans_dir in TRANSLATION_DIRECTIONS


def test_deepseek_requires_api_key() -> None:
    svc = AiService(AppConfig(deepseek_api_key=""))
    with pytest.raises(AiServiceError, match="DEEPSEEK_API_KEY"):
        svc.run("revise", "Texto de teste", model_provider="deepseek")


def test_all_six_translation_directions_supported() -> None:
    expected = {"pt-en", "en-pt", "pt-zh", "zh-pt", "en-zh", "zh-en"}
    assert set(TRANSLATION_DIRECTIONS.keys()) == expected

    cfg = AppConfig()
    svc = AiService(cfg)
    for direction in expected:
        sys_prompt, txt = svc._build_prompt("translate", "Ola", direction)
        assert txt == "Ola"
        assert "tradutor profissional" in sys_prompt.lower()


def test_ai_service_rejects_empty_text() -> None:
    svc = AiService(AppConfig())
    with pytest.raises(AiServiceError, match="Sem texto"):
        svc.run("revise", "   ")


def test_parse_hotkey_valid() -> None:
    keys = parse_hotkey(["ctrl", "alt", "f12"])
    assert len(keys) == 3


def test_button_1_handy_ptt_works_on_p2_and_p3() -> None:
    cfg = AppConfig(handy_hotkey=["ctrl", "alt", "f12"])
    win = MagicMock()
    win.get_clipboard_text.return_value = ""
    app = DeskControlApp(cfg, win=win, ai=MagicMock())
    app.bridge = MagicMock()

    for page in (2, 3):
        app.handle_message({"t": "btn", "page": page, "id": 1, "ev": "down"})
        app.handle_message({"t": "btn", "page": page, "id": 1, "ev": "up"})

    # P1 (B1=Mic) e P4 (B1=Pomodoro) nao disparam Handy PTT
    app.handle_message({"t": "btn", "page": 4, "id": 1, "ev": "click"})

    assert win.handy_ptt_down.call_count == 2
    assert win.handy_ptt_up.call_count == 2


def test_k0_options_update_runtime_state() -> None:
    cfg = AppConfig()
    win = MagicMock()
    win.toggle_keyboard_layout.return_value = "US"
    app = DeskControlApp(cfg, win=win, ai=MagicMock())
    app.bridge = MagicMock()

    app.handle_message({"t": "opt", "page": 2, "key": "kbd_layout", "val": "toggle"})
    app.handle_message({"t": "opt", "page": 3, "key": "ai_model", "val": "claude"})
    app.handle_message({"t": "opt", "page": 3, "key": "trans_dir", "val": "pt-zh"})
    app.handle_message({"t": "opt", "page": 3, "key": "ai_paste", "val": False})

    win.toggle_keyboard_layout.assert_called_once()
    assert app.ai_model == "claude"
    assert app.trans_dir == "pt-zh"
    assert app.ai_paste is False


def test_page2_and_page4_button_routing() -> None:
    cfg = AppConfig()
    win = MagicMock()
    win.meeting_toggle_hand.return_value = "Meet"
    win.toggle_mic_mute.return_value = True
    win.cycle_audio_output.return_value = "Headset"
    app = DeskControlApp(cfg, win=win, ai=MagicMock())
    app.bridge = MagicMock()

    app.handle_message({"t": "btn", "page": 2, "id": 2, "ev": "click"})
    app.handle_message({"t": "btn", "page": 2, "id": 3, "ev": "click"})
    app.handle_message({"t": "btn", "page": 2, "id": 4, "ev": "click"})
    app.handle_message({"t": "btn", "page": 2, "id": 5, "ev": "click"})
    app.handle_message({"t": "btn", "page": 2, "id": 5, "ev": "long"})
    app.handle_message({"t": "btn", "page": 2, "id": 6, "ev": "long"})

    # P4 (Pomodoro) e P5 (Arcade) sao locais: B1..B6 nao disparam atalhos de midia/janelas
    for page in (4, 5):
        for btn_id in (1, 2, 3, 4, 5, 6):
            app.handle_message({"t": "btn", "page": page, "id": btn_id, "ev": "click"})
    app.handle_message({"t": "pomo", "ev": "done", "phase": "work"})
    app.handle_message({"t": "pomo", "ev": "done", "phase": "long_break"})

    win.meeting_toggle_hand.assert_called_once()
    win.toggle_mic_mute.assert_called_once()
    win.cycle_audio_output.assert_called_once()
    win.snip_screen.assert_called_once()
    win.open_clipboard_history.assert_called_once()
    win.lock_pc.assert_called_once()
    win.media_play_pause.assert_not_called()
    win.switch_window.assert_not_called()


def test_compute_spectrum_frame_silence_bass_and_treble() -> None:
    sr = 48000
    t = np.arange(2048, dtype=np.float32) / sr

    # Silencio -> todas as bandas zeradas e sem beat
    bands, rms, beat, bass_avg = compute_spectrum_frame(np.zeros(2048, dtype=np.float32), sr, 20.0)
    assert bands == [0] * 16
    assert rms == 0
    assert beat is False
    assert bass_avg < 20.0

    # Senoide grave 80 Hz -> excita bandas baixas e dispara beat
    bass_sig = 0.75 * np.sin(2.0 * np.pi * 80.0 * t).astype(np.float32)
    bands_low, rms_low, beat_low, _ = compute_spectrum_frame(bass_sig, sr, 0.0, allow_beat=True)
    assert len(bands_low) == 16
    assert max(bands_low[:3]) > 100
    assert max(bands_low[:3]) > max(bands_low[10:])
    assert rms_low > 50
    assert beat_low is True

    # Senoide aguda 6000 Hz -> excita bandas superiores
    high_sig = 0.65 * np.sin(2.0 * np.pi * 6000.0 * t).astype(np.float32)
    bands_hi, rms_hi, _, _ = compute_spectrum_frame(high_sig, sr, 0.0, allow_beat=False)
    assert max(bands_hi[10:]) > 100
    assert max(bands_hi[10:]) > max(bands_hi[:3])
    assert rms_hi > 40

    hex_str = encode_bands_hex(bands_low)
    assert len(hex_str) == 32
    assert all(c in "0123456789ABCDEF" for c in hex_str)


def test_page1_visualizer_sync_and_button_routing() -> None:
    cfg = AppConfig()
    win = MagicMock()
    win.get_audio_state.return_value = (60, False, False, "Headset")
    win.get_keyboard_layout.return_value = "PT-BR"
    win.toggle_mic_mute.return_value = True
    win.cycle_audio_output.return_value = "Speakers"
    vis = MagicMock()

    app = DeskControlApp(cfg, win=win, ai=MagicMock(), visualizer=vis)
    app.bridge = MagicMock()

    # Handshake e troca de pagina controlam ativacao do visualizador (P1)
    app.handle_message({"t": "hello", "fw": "1.0.0", "page": 1})
    assert app.current_page == 1
    vis.set_active.assert_called_with(True)

    app.handle_message({"t": "page", "page": 2})
    assert app.current_page == 2
    vis.set_active.assert_called_with(False)

    app.handle_message({"t": "page", "page": 1})
    assert app.current_page == 1
    vis.set_active.assert_called_with(True)

    # Botoes da P1 (B1=Mic, B2=Saida, B3=Play, B4=Avanca, B5=Anterior)
    app.handle_message({"t": "btn", "page": 1, "id": 1, "ev": "click"})
    app.handle_message({"t": "btn", "page": 1, "id": 2, "ev": "click"})
    app.handle_message({"t": "btn", "page": 1, "id": 3, "ev": "click"})
    app.handle_message({"t": "btn", "page": 1, "id": 4, "ev": "click"})
    app.handle_message({"t": "btn", "page": 1, "id": 5, "ev": "click"})

    win.toggle_mic_mute.assert_called_once()
    win.cycle_audio_output.assert_called_once()
    vis.notify_device_changed.assert_called_once()
    win.media_play_pause.assert_called_once()
    win.media_next.assert_called_once()
    win.media_previous.assert_called_once()


def test_page3_b6_pastes_latest_ai_or_dictated_text() -> None:
    cfg = AppConfig()
    assert cfg.ai_paste is False

    win = MagicMock()
    win.get_clipboard_text.return_value = ""
    app = DeskControlApp(cfg, win=win, ai=MagicMock())
    app.bridge = MagicMock()

    app._publish_p3_text("Olá, ação revisada!", "ai")
    app.bridge.send.assert_called_with({"t": "ai_text", "src": "ai", "text": "Ola, acao revisada!"})

    app.handle_message({"t": "btn", "page": 3, "id": 6, "ev": "click"})
    win.copy_or_paste_text.assert_called_with("Olá, ação revisada!", paste=True)

    app.handle_message({"t": "btn", "page": 3, "id": 6, "ev": "long"})
    win.copy_or_paste_text.assert_called_with("Olá, ação revisada!", paste=False)
    win.open_clipboard_history.assert_called_once()


def test_handy_db_watcher_and_ai_fallback_to_p3_text(tmp_path: Path) -> None:
    db_file = tmp_path / "history.db"
    conn = sqlite3.connect(db_file)
    conn.execute(
        "CREATE TABLE transcription_history ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT, file_name TEXT, timestamp INTEGER, "
        "saved BOOLEAN, title TEXT, transcription_text TEXT NOT NULL, post_processed_text TEXT)"
    )
    conn.execute(
        "INSERT INTO transcription_history (file_name, timestamp, saved, title, transcription_text, post_processed_text) "
        "VALUES ('old.wav', 1, 0, 'old', 'antigo', NULL)"
    )
    conn.commit()

    win = MagicMock()
    win.grab_selected_text.return_value = ""
    ai = MagicMock()
    ai.run.return_value = "Texto revisado pela IA!"

    app = DeskControlApp(AppConfig(), win=win, ai=ai, handy_db_path=db_file)
    app.bridge = MagicMock()

    # Entrada antiga no boot nao dispara envio
    assert app._poll_handy_history() is False

    # Nova fala no Handy (com pos-processamento preenchido) vai para P3 TFT
    conn.execute(
        "INSERT INTO transcription_history (file_name, timestamp, saved, title, transcription_text, post_processed_text) "
        "VALUES ('new.wav', 2, 0, 'new', 'ola mundo cru', 'Olá, mundo limpo!')"
    )
    conn.commit()
    conn.close()

    assert app._poll_handy_history() is True
    app.bridge.send.assert_called_with({"t": "ai_text", "src": "dict", "text": "Ola, mundo limpo!"})

    # Sem selecao no Windows, B2 (Revisar) usa o texto ditado em P3 e mostra resposta IA no TFT
    app.handle_message({"t": "btn", "page": 3, "id": 2, "ev": "click"})
    import time
    for _ in range(20):
        if any(c.args and c.args[0].get("t") == "ai" and c.args[0].get("status") == "done" for c in app.bridge.send.call_args_list):
            break
        time.sleep(0.05)

    ai.run.assert_called_once()
    assert ai.run.call_args.kwargs["text"] == "Olá, mundo limpo!"
    sent = [c.args[0] for c in app.bridge.send.call_args_list]
    assert {"t": "ai_text", "src": "ai", "text": "Texto revisado pela IA!"} in sent
    win.copy_or_paste_text.assert_not_called()


def test_encoder_volume_and_mute_routing() -> None:
    cfg = AppConfig(volume_step=2)
    win = MagicMock()
    win.adjust_volume.side_effect = [(56, False), (52, False)]
    win.toggle_audio_mute.return_value = (52, True)
    app = DeskControlApp(cfg, win=win, ai=MagicMock(), visualizer=MagicMock())
    app.bridge = MagicMock()

    app.handle_message({"t": "enc", "delta": 3})
    win.adjust_volume.assert_called_with(3, 2)
    app.bridge.send.assert_called_with({"t": "state", "vol": 56, "mute": False})
    assert app._last_state["vol"] == 56
    assert app._last_state["mute"] is False

    app.handle_message({"t": "enc", "delta": -2})
    win.adjust_volume.assert_called_with(-2, 2)
    app.bridge.send.assert_called_with({"t": "state", "vol": 52, "mute": False})
    assert app._last_state["vol"] == 52

    app.handle_message({"t": "enc_btn", "ev": "click"})
    win.toggle_audio_mute.assert_called_once()
    app.bridge.send.assert_called_with({"t": "state", "vol": 52, "mute": True})
    assert app._last_state["mute"] is True


def test_parse_hotkey_volume_keys() -> None:
    keys = parse_hotkey(["volume_up", "volume_down", "volume_mute"])
    assert keys == [(0xAF, True), (0xAE, True), (0xAD, True)]


def test_page3_selection_routes_b6_and_ai() -> None:
    cfg = AppConfig()
    win = MagicMock()
    win.grab_selected_text.return_value = ""
    ai = MagicMock()
    ai.run.return_value = "Trecho traduzido"
    app = DeskControlApp(cfg, win=win, ai=ai)
    app.bridge = MagicMock()

    app._publish_p3_text("Texto completo exibido em P3", "ai")
    app.handle_message({"t": "p3_sel", "active": True, "text": "exibido em P3"})

    # B6 click cola somente o trecho selecionado
    app.handle_message({"t": "btn", "page": 3, "id": 6, "ev": "click"})
    win.copy_or_paste_text.assert_called_with("exibido em P3", paste=True)

    # B6 long copia somente o trecho selecionado e abre Win+V
    app.handle_message({"t": "btn", "page": 3, "id": 6, "ev": "long"})
    win.copy_or_paste_text.assert_called_with("exibido em P3", paste=False)
    win.open_clipboard_history.assert_called_once()

    # Sem selecao no PC, acao IA em P3 usa o trecho selecionado no ESP32
    app.handle_message({"t": "btn", "page": 3, "id": 3, "ev": "click"})
    import time
    for _ in range(20):
        if any(c.args and c.args[0].get("t") == "ai" and c.args[0].get("status") == "done" for c in app.bridge.send.call_args_list):
            break
        time.sleep(0.05)
    assert ai.run.call_args.kwargs["text"] == "exibido em P3"
    win.grab_selected_text.assert_not_called()

    # Limpar selecao faz B6 voltar a colar o texto completo (o novo resultado da IA)
    app.handle_message({"t": "p3_sel", "active": False, "text": ""})
    app.handle_message({"t": "btn", "page": 3, "id": 6, "ev": "click"})
    win.copy_or_paste_text.assert_called_with("Trecho traduzido", paste=True)


def test_ai_tasks_never_auto_paste_even_if_configured() -> None:
    cfg = AppConfig(ai_paste=True)
    win = MagicMock()
    win.grab_selected_text.return_value = "Texto base"
    ai = MagicMock()
    ai.run.return_value = "Saida IA"
    app = DeskControlApp(cfg, win=win, ai=ai)
    app.bridge = MagicMock()
    app.handle_message({"t": "opt", "page": 3, "key": "ai_paste", "val": True})
    assert app.ai_paste is False

    import time
    for btn_id in (2, 3, 4):
        app.handle_message({"t": "btn", "page": 3, "id": btn_id, "ev": "click"})
        for _ in range(20):
            if any(
                c.args and c.args[0].get("t") == "ai" and c.args[0].get("status") == "done"
                for c in app.bridge.send.call_args_list
            ):
                break
            time.sleep(0.05)
        app.bridge.send.reset_mock()

    win.copy_or_paste_text.assert_not_called()
    app.handle_message({"t": "btn", "page": 3, "id": 6, "ev": "click"})
    win.copy_or_paste_text.assert_called_once_with("Saida IA", paste=True)

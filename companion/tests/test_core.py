from __future__ import annotations

from pathlib import Path
from unittest.mock import MagicMock

import pytest

from desk_control.ai_service import TRANSLATION_DIRECTIONS, AiService, AiServiceError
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


def test_button_1_handy_ptt_works_on_all_pages() -> None:
    cfg = AppConfig(handy_hotkey=["ctrl", "alt", "f12"])
    win = MagicMock()
    app = DeskControlApp(cfg, win=win, ai=MagicMock())
    app.bridge = MagicMock()

    for page in (1, 2, 3):
        app.handle_message({"t": "btn", "page": page, "id": 1, "ev": "down"})
        app.handle_message({"t": "btn", "page": page, "id": 1, "ev": "up"})

    assert win.handy_ptt_down.call_count == 3
    assert win.handy_ptt_up.call_count == 3


def test_k0_options_update_runtime_state() -> None:
    cfg = AppConfig()
    win = MagicMock()
    win.toggle_keyboard_layout.return_value = "US"
    app = DeskControlApp(cfg, win=win, ai=MagicMock())
    app.bridge = MagicMock()

    app.handle_message({"t": "opt", "page": 1, "key": "kbd_layout", "val": "toggle"})
    app.handle_message({"t": "opt", "page": 2, "key": "ai_model", "val": "claude"})
    app.handle_message({"t": "opt", "page": 2, "key": "trans_dir", "val": "pt-zh"})
    app.handle_message({"t": "opt", "page": 2, "key": "ai_paste", "val": False})

    win.toggle_keyboard_layout.assert_called_once()
    assert app.ai_model == "claude"
    assert app.trans_dir == "pt-zh"
    assert app.ai_paste is False


def test_page1_and_page3_button_routing() -> None:
    cfg = AppConfig()
    win = MagicMock()
    win.meeting_toggle_hand.return_value = "Meet"
    win.toggle_mic_mute.return_value = True
    win.cycle_audio_output.return_value = "Headset"
    app = DeskControlApp(cfg, win=win, ai=MagicMock())
    app.bridge = MagicMock()

    app.handle_message({"t": "btn", "page": 1, "id": 2, "ev": "click"})
    app.handle_message({"t": "btn", "page": 1, "id": 3, "ev": "click"})
    app.handle_message({"t": "btn", "page": 1, "id": 4, "ev": "click"})
    app.handle_message({"t": "btn", "page": 1, "id": 5, "ev": "click"})
    app.handle_message({"t": "btn", "page": 1, "id": 5, "ev": "long"})
    app.handle_message({"t": "btn", "page": 1, "id": 6, "ev": "long"})
    app.handle_message({"t": "btn", "page": 3, "id": 3, "ev": "click"})
    app.handle_message({"t": "btn", "page": 3, "id": 6, "ev": "click"})

    win.meeting_toggle_hand.assert_called_once()
    win.toggle_mic_mute.assert_called_once()
    win.cycle_audio_output.assert_called_once()
    win.snip_screen.assert_called_once()
    win.open_clipboard_history.assert_called_once()
    win.lock_pc.assert_called_once()
    win.media_play_pause.assert_called_once()
    win.switch_window.assert_called_once()

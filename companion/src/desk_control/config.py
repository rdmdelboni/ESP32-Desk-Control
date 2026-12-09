from __future__ import annotations

import json
import os
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

from dotenv import load_dotenv


@dataclass
class QuickPrompt:
    label: str
    text: str


@dataclass
class AppConfig:
    serial_port: str = "auto"
    baudrate: int = 115200
    handy_hotkey: list[str] = field(default_factory=lambda: ["ctrl", "alt", "f12"])
    volume_step: int = 2
    ai_model: str = "deepseek"
    deepseek_model: str = "deepseek-chat"
    deepseek_base_url: str = "https://api.deepseek.com"
    claude_model: str = "claude-sonnet-4-20250514"
    trans_dir: str = "pt-en"
    ai_paste: bool = False
    meeting_app: str = "auto"
    agent_target: str = "antigravity"
    audio_outputs: list[str] = field(default_factory=list)
    app_urls: dict[str, str] = field(
        default_factory=lambda: {
            "deepseek": "https://chat.deepseek.com",
            "claude": "https://claude.ai",
        }
    )
    prompts: list[QuickPrompt] = field(default_factory=list)
    deepseek_api_key: str = ""
    anthropic_api_key: str = ""

    @classmethod
    def load(cls, base_dir: Path | None = None) -> "AppConfig":
        root = base_dir or Path.cwd()
        load_dotenv(root / ".env")

        cfg_path = root / "config.json"
        if not cfg_path.exists():
            cfg_path = root / "config.example.json"

        raw: dict[str, Any] = {}
        if cfg_path.exists():
            raw = json.loads(cfg_path.read_text(encoding="utf-8"))

        prompts = [
            QuickPrompt(label=p["label"][:23], text=p["text"])
            for p in raw.get("prompts", [])
            if isinstance(p, dict) and "label" in p and "text" in p
        ]

        return cls(
            serial_port=str(raw.get("serial_port", "auto")),
            baudrate=int(raw.get("baudrate", 115200)),
            handy_hotkey=list(raw.get("handy_hotkey", ["ctrl", "alt", "f12"])),
            volume_step=int(raw.get("volume_step", 2)),
            ai_model=str(raw.get("ai_model", "deepseek")),
            deepseek_model=str(raw.get("deepseek_model", "deepseek-chat")),
            deepseek_base_url=str(raw.get("deepseek_base_url", "https://api.deepseek.com")),
            claude_model=str(raw.get("claude_model", "claude-sonnet-4-20250514")),
            trans_dir=str(raw.get("trans_dir", "pt-en")),
            ai_paste=bool(raw.get("ai_paste", False)),
            meeting_app=str(raw.get("meeting_app", "auto")),
            agent_target=str(raw.get("agent_target", "antigravity")),
            audio_outputs=list(raw.get("audio_outputs", [])),
            app_urls=dict(
                raw.get(
                    "app_urls",
                    {
                        "deepseek": "https://chat.deepseek.com",
                        "claude": "https://claude.ai",
                    },
                )
            ),
            prompts=prompts,
            deepseek_api_key=os.getenv("DEEPSEEK_API_KEY", "").strip(),
            anthropic_api_key=os.getenv("ANTHROPIC_API_KEY", "").strip(),
        )

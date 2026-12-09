from __future__ import annotations

import ctypes
import logging
import sys
import time
import warnings
import webbrowser
from ctypes import HRESULT, wintypes
from typing import Iterable

import pyperclip

logger = logging.getLogger(__name__)

# Codigos de idioma Windows (primario)
LANG_PT_BR = 0x0416
LANG_EN_US = 0x0409

WM_INPUTLANGCHANGEREQUEST = 0x0050
INPUTLANGCHANGE_FORWARD = 0x0002

INPUT_KEYBOARD = 1
KEYEVENTF_EXTENDEDKEY = 0x0001
KEYEVENTF_KEYUP = 0x0002

# Virtual-Key codes Windows + flag se e tecla estendida
VK_MAP: dict[str, tuple[int, bool]] = {
    "ctrl": (0xA2, False),       # VK_LCONTROL
    "control": (0xA2, False),
    "alt": (0xA4, False),        # VK_LMENU
    "shift": (0xA0, False),      # VK_LSHIFT
    "win": (0x5B, True),         # VK_LWIN
    "cmd": (0x5B, True),
    "super": (0x5B, True),
    "space": (0x20, False),
    "enter": (0x0D, False),
    "esc": (0x1B, False),
    "tab": (0x09, False),
    "left": (0x25, True),
    "up": (0x26, True),
    "right": (0x27, True),
    "down": (0x28, True),
    "f1": (0x70, False),
    "f2": (0x71, False),
    "f3": (0x72, False),
    "f4": (0x73, False),
    "f5": (0x74, False),
    "f6": (0x75, False),
    "f7": (0x76, False),
    "f8": (0x77, False),
    "f9": (0x78, False),
    "f10": (0x79, False),
    "f11": (0x7A, False),
    "f12": (0x7B, False),
    "f13": (0x7C, False),
    "f14": (0x7D, False),
    "f15": (0x7E, False),
    "media_next": (0xB0, True),
    "media_previous": (0xB1, True),
    "media_play_pause": (0xB3, True),
    "volume_mute": (0xAD, True),
    "volume_down": (0xAE, True),
    "volume_up": (0xAF, True),
}


class _KEYBDINPUT(ctypes.Structure):
    _fields_ = [
        ("wVk", wintypes.WORD),
        ("wScan", wintypes.WORD),
        ("dwFlags", wintypes.DWORD),
        ("time", wintypes.DWORD),
        ("dwExtraInfo", ctypes.c_size_t),
    ]


class _MOUSEINPUT(ctypes.Structure):
    _fields_ = [
        ("dx", wintypes.LONG),
        ("dy", wintypes.LONG),
        ("mouseData", wintypes.DWORD),
        ("dwFlags", wintypes.DWORD),
        ("time", wintypes.DWORD),
        ("dwExtraInfo", ctypes.c_size_t),
    ]


class _HARDWAREINPUT(ctypes.Structure):
    _fields_ = [
        ("uMsg", wintypes.DWORD),
        ("wParamL", wintypes.WORD),
        ("wParamH", wintypes.WORD),
    ]


class _INPUT_UNION(ctypes.Union):
    _fields_ = [
        ("ki", _KEYBDINPUT),
        ("mi", _MOUSEINPUT),
        ("hi", _HARDWAREINPUT),
    ]


class _INPUT(ctypes.Structure):
    _fields_ = [
        ("type", wintypes.DWORD),
        ("union", _INPUT_UNION),
    ]


MEETING_PATTERNS: dict[str, tuple[str, ...]] = {
    "meet": ("google meet", "meet - "),
    "teams": ("microsoft teams", " | teams"),
    "zoom": ("zoom meeting", "zoom workplace"),
}

MEETING_HAND_HOTKEYS: dict[str, list[str]] = {
    "meet": ["ctrl", "alt", "h"],
    "teams": ["ctrl", "shift", "k"],
    "zoom": ["alt", "y"],
}

MEETING_CAM_HOTKEYS: dict[str, list[str]] = {
    "meet": ["ctrl", "e"],
    "teams": ["ctrl", "shift", "o"],
    "zoom": ["alt", "v"],
}


def parse_hotkey(keys: Iterable[str]) -> list[tuple[int, bool]]:
    resolved: list[tuple[int, bool]] = []
    for k in keys:
        kl = k.strip().lower()
        if kl in VK_MAP:
            resolved.append(VK_MAP[kl])
        elif len(kl) == 1 and kl.isalnum():
            resolved.append((ord(kl.upper()), False))
        else:
            raise ValueError(f"Tecla desconhecida no hotkey: {k}")
    return resolved


class WindowsController:
    """Integracao nativa com Windows: SendInput, audio/mic (pycaw), layout, reunioes e janelas."""

    def __init__(self, audio_outputs: list[str] | None = None, app_urls: dict[str, str] | None = None) -> None:
        self._ptt_held: list[tuple[int, bool]] = []
        self._audio_outputs = audio_outputs or []
        self._audio_idx = 0
        self._current_audio_label = "Padrao"
        self._last_vol_pct = 50
        self._last_muted = False
        self._app_urls = app_urls or {
            "deepseek": "https://chat.deepseek.com",
            "claude": "https://claude.ai",
        }
        self._is_win = sys.platform == "win32"

    # --- Teclado / Atalhos via SendInput nativo ---
    def _send_key(self, vk: int, extended: bool, key_up: bool) -> None:
        if not self._is_win:
            return
        user32 = ctypes.windll.user32
        scan = user32.MapVirtualKeyW(vk, 0)
        flags = 0
        if extended:
            flags |= KEYEVENTF_EXTENDEDKEY
        if key_up:
            flags |= KEYEVENTF_KEYUP

        inp = _INPUT(
            type=INPUT_KEYBOARD,
            union=_INPUT_UNION(
                ki=_KEYBDINPUT(
                    wVk=vk,
                    wScan=scan,
                    dwFlags=flags,
                    time=0,
                    dwExtraInfo=0,
                )
            ),
        )
        user32.SendInput(1, ctypes.byref(inp), ctypes.sizeof(_INPUT))

    def send_hotkey(self, keys: Iterable[str]) -> None:
        combo = parse_hotkey(keys)
        for i, (vk, ext) in enumerate(combo):
            self._send_key(vk, ext, key_up=False)
            if i < len(combo) - 1:
                time.sleep(0.015)
        time.sleep(0.05)
        for vk, ext in reversed(combo):
            self._send_key(vk, ext, key_up=True)
            time.sleep(0.01)

    def handy_ptt_down(self, hotkey: list[str]) -> None:
        if self._ptt_held:
            return
        combo = parse_hotkey(hotkey)
        for i, (vk, ext) in enumerate(combo):
            self._send_key(vk, ext, key_up=False)
            if i < len(combo) - 1:
                time.sleep(0.015)
        self._ptt_held = combo

    def handy_ptt_up(self) -> None:
        if not self._ptt_held:
            return
        for i, (vk, ext) in enumerate(reversed(self._ptt_held)):
            self._send_key(vk, ext, key_up=True)
            if i < len(self._ptt_held) - 1:
                time.sleep(0.01)
        self._ptt_held.clear()

    def snip_screen(self) -> None:
        self.send_hotkey(["win", "shift", "s"])

    def open_clipboard_history(self) -> None:
        self.send_hotkey(["win", "v"])

    def lock_pc(self) -> None:
        if self._is_win:
            ctypes.windll.user32.LockWorkStation()

    def media_play_pause(self) -> None:
        self.send_hotkey(["media_play_pause"])

    def media_next(self) -> None:
        self.send_hotkey(["media_next"])

    def media_previous(self) -> None:
        self.send_hotkey(["media_previous"])

    def switch_desktop(self, direction: str) -> None:
        arrow = "right" if direction == "next" else "left"
        self.send_hotkey(["ctrl", "win", arrow])

    def switch_window(self) -> None:
        self.send_hotkey(["alt", "tab"])

    def open_task_view(self) -> None:
        self.send_hotkey(["win", "tab"])

    def get_clipboard_text(self) -> str:
        try:
            txt = pyperclip.paste()
            return txt if isinstance(txt, str) else ""
        except Exception:
            return ""

    # --- Clipboard / Selecao ---
    def _is_own_console_foreground(self) -> bool:
        if not self._is_win:
            return False
        try:
            user32 = ctypes.windll.user32
            kernel32 = ctypes.windll.kernel32
            hwnd = user32.GetForegroundWindow()
            if not hwnd:
                return False
            console_hwnd = kernel32.GetConsoleWindow()
            if console_hwnd and hwnd == console_hwnd:
                return True
            buf = ctypes.create_unicode_buffer(256)
            if user32.GetWindowTextW(hwnd, buf, 256) > 0:
                if "esp32 desk control" in buf.value.lower():
                    return True
        except Exception:
            pass
        return False

    def grab_selected_text(self) -> str:
        # Evita enviar Ctrl+C para o proprio terminal do companion (o que encerraria o app via SIGINT)
        if self._is_own_console_foreground():
            return ""

        previous = ""
        try:
            previous = pyperclip.paste()
        except Exception:
            pass

        sentinel = f"__DESK_CTRL_EMPTY_{time.time_ns()}__"
        try:
            pyperclip.copy(sentinel)
        except Exception:
            pass

        self.send_hotkey(["ctrl", "c"])
        time.sleep(0.18)

        selected = ""
        try:
            selected = pyperclip.paste()
        except Exception:
            pass

        if selected == sentinel:
            try:
                pyperclip.copy(previous)
            except Exception:
                pass
            return ""
        return selected

    def copy_or_paste_text(self, text: str, paste: bool) -> None:
        pyperclip.copy(text)
        if paste:
            time.sleep(0.06)
            self.send_hotkey(["ctrl", "v"])

    # --- Layout do Teclado (Win32 API) ---
    def get_keyboard_layout(self) -> str:
        if not self._is_win:
            return "PT-BR"
        try:
            user32 = ctypes.windll.user32
            hwnd = user32.GetForegroundWindow()
            thread_id = user32.GetWindowThreadProcessId(hwnd, None)
            hkl = user32.GetKeyboardLayout(thread_id)
            lang_id = hkl & 0xFFFF
            if lang_id == LANG_EN_US:
                return "US"
            if lang_id == LANG_PT_BR:
                return "PT-BR"
            return f"0x{lang_id:04X}"
        except Exception as exc:
            logger.debug("Erro lendo layout teclado: %s", exc)
            return "PT-BR"

    def toggle_keyboard_layout(self) -> str:
        if not self._is_win:
            return "US"
        try:
            user32 = ctypes.windll.user32
            hwnd = user32.GetForegroundWindow()
            if hwnd:
                user32.PostMessageW(hwnd, WM_INPUTLANGCHANGEREQUEST, INPUTLANGCHANGE_FORWARD, 0)
                time.sleep(0.12)
            return self.get_keyboard_layout()
        except Exception as exc:
            logger.warning("Erro alternando layout via PostMessage, usando Win+Space: %s", exc)
            self.send_hotkey(["win", "space"])
            time.sleep(0.15)
            return self.get_keyboard_layout()

    # --- Audio & Microfone Global (pycaw / CoreAudio) ---
    def _get_endpoint_volume(self, capture: bool = False):
        import comtypes
        from comtypes import CLSCTX_ALL
        from pycaw.pycaw import AudioUtilities, IAudioEndpointVolume

        comtypes.CoInitialize()
        if not capture:
            device = AudioUtilities.GetSpeakers()
            if hasattr(device, "EndpointVolume"):
                return device.EndpointVolume
        else:
            # eCapture = 1, eConsole = 0
            enumerator = AudioUtilities.GetDeviceEnumerator()
            device = enumerator.GetDefaultAudioEndpoint(1, 0)
        interface = device.Activate(IAudioEndpointVolume._iid_, CLSCTX_ALL, None)
        return interface.QueryInterface(IAudioEndpointVolume)

    def get_audio_state(self) -> tuple[int, bool, bool, str]:
        """Retorna (volume_pct, audio_muted, mic_muted, audio_label)."""
        if not self._is_win:
            return 50, False, False, self._current_audio_label

        vol_pct = 50
        audio_muted = False
        mic_muted = False
        audio_label = self._current_audio_label
        try:
            import comtypes
            from pycaw.pycaw import AudioUtilities

            comtypes.CoInitialize()
            dev = AudioUtilities.GetSpeakers()
            if getattr(dev, "FriendlyName", None):
                audio_label = self._short_audio_name(dev.FriendlyName)
                self._current_audio_label = audio_label
            spk = dev.EndpointVolume if hasattr(dev, "EndpointVolume") else self._get_endpoint_volume(capture=False)
            vol_pct = int(round(spk.GetMasterVolumeLevelScalar() * 100))
            audio_muted = bool(spk.GetMute())
            self._last_vol_pct = vol_pct
            self._last_muted = audio_muted
        except Exception as exc:
            logger.debug("Erro lendo volume speakers: %s", exc)

        try:
            mic = self._get_endpoint_volume(capture=True)
            mic_muted = bool(mic.GetMute())
        except Exception as exc:
            logger.debug("Erro lendo mic mute: %s", exc)

        return vol_pct, audio_muted, mic_muted, audio_label

    @staticmethod
    def _short_audio_name(friendly_name: str) -> str:
        base = friendly_name.split("(")[0].strip() or friendly_name.strip()
        return base[:12]

    def adjust_volume(self, delta_steps: int, step_pct: int = 2) -> tuple[int, bool]:
        if not self._is_win:
            return self._last_vol_pct, self._last_muted
        try:
            spk = self._get_endpoint_volume(capture=False)
            cur = spk.GetMasterVolumeLevelScalar()
            nxt = max(0.0, min(1.0, cur + (delta_steps * step_pct / 100.0)))
            spk.SetMasterVolumeLevelScalar(nxt, None)
            if spk.GetMute() and delta_steps > 0:
                spk.SetMute(0, None)
            vol_pct = int(round(nxt * 100))
            muted = bool(spk.GetMute())
            self._last_vol_pct = vol_pct
            self._last_muted = muted
            return vol_pct, muted
        except Exception as exc:
            logger.warning("Erro ajustando volume via pycaw, usando fallback tecla media: %s", exc)
            key = "volume_up" if delta_steps > 0 else "volume_down"
            repeats = min(10, abs(delta_steps))
            for _ in range(repeats):
                self.send_hotkey([key])
            self._last_vol_pct = max(0, min(100, self._last_vol_pct + delta_steps * step_pct))
            if delta_steps > 0:
                self._last_muted = False
            return self._last_vol_pct, self._last_muted

    def toggle_audio_mute(self) -> tuple[int, bool]:
        if not self._is_win:
            return self._last_vol_pct, True
        try:
            spk = self._get_endpoint_volume(capture=False)
            new_mute = 0 if spk.GetMute() else 1
            spk.SetMute(new_mute, None)
            vol_pct = int(round(spk.GetMasterVolumeLevelScalar() * 100))
            muted = bool(new_mute)
            self._last_vol_pct = vol_pct
            self._last_muted = muted
            return vol_pct, muted
        except Exception as exc:
            logger.warning("Erro alternando mute audio via pycaw, usando fallback tecla media: %s", exc)
            self.send_hotkey(["volume_mute"])
            self._last_muted = not self._last_muted
            return self._last_vol_pct, self._last_muted

    def toggle_mic_mute(self) -> bool:
        if not self._is_win:
            return True
        try:
            mic = self._get_endpoint_volume(capture=True)
            new_mute = 0 if mic.GetMute() else 1
            mic.SetMute(new_mute, None)
            return bool(new_mute)
        except Exception as exc:
            logger.warning("Erro alternando mute microfone: %s", exc)
            return False

    def cycle_audio_output(self) -> str:
        """Alterna o dispositivo de saida de audio padrao no Windows via IPolicyConfig."""
        if not self._is_win:
            return "Padrao"

        try:
            import comtypes
            from comtypes import COMMETHOD, GUID, IUnknown
            from pycaw.pycaw import AudioUtilities

            comtypes.CoInitialize()
            with warnings.catch_warnings():
                warnings.simplefilter("ignore", UserWarning)
                active_playback = [
                    d for d in AudioUtilities.GetAllDevices()
                    if getattr(d, "FriendlyName", None)
                    and getattr(d, "id", "").startswith("{0.0.0.")
                    and getattr(getattr(d, "state", None), "value", 0) == 1
                ]

            if not active_playback:
                return self._current_audio_label

            # Se config.json listar nomes preferidos, filtra nessa ordem
            candidates = []
            if self._audio_outputs:
                for pref in self._audio_outputs:
                    for d in active_playback:
                        if pref.lower() in d.FriendlyName.lower():
                            candidates.append(d)
                            break
            if not candidates:
                candidates = active_playback

            current_id = getattr(AudioUtilities.GetSpeakers(), "id", "")
            next_idx = 0
            for idx, dev in enumerate(candidates):
                if dev.id == current_id:
                    next_idx = (idx + 1) % len(candidates)
                    break
            else:
                next_idx = (self._audio_idx + 1) % len(candidates)

            self._audio_idx = next_idx
            target = candidates[next_idx]

            class _IPolicyConfig(IUnknown):
                _iid_ = GUID("{f8679f50-850a-41cf-9c72-430f290290c8}")
                _methods_ = [
                    COMMETHOD([], HRESULT, "GetMixFormat", (["in"], wintypes.LPCWSTR, "pszDeviceName"), (["out"], ctypes.POINTER(ctypes.c_void_p), "ppFormat")),
                    COMMETHOD([], HRESULT, "GetDeviceFormat", (["in"], wintypes.LPCWSTR, "pszDeviceName"), (["in"], wintypes.BOOL, "bDefault"), (["out"], ctypes.POINTER(ctypes.c_void_p), "ppFormat")),
                    COMMETHOD([], HRESULT, "ResetDeviceFormat", (["in"], wintypes.LPCWSTR, "pszDeviceName")),
                    COMMETHOD([], HRESULT, "SetDeviceFormat", (["in"], wintypes.LPCWSTR, "pszDeviceName"), (["in"], ctypes.c_void_p, "pEndpointFormat"), (["in"], ctypes.c_void_p, "pMixFormat")),
                    COMMETHOD([], HRESULT, "GetProcessingPeriod", (["in"], wintypes.LPCWSTR, "pszDeviceName"), (["in"], wintypes.BOOL, "bDefault"), (["out"], ctypes.POINTER(ctypes.c_int64), "pmftDefault"), (["out"], ctypes.POINTER(ctypes.c_int64), "pmftMin")),
                    COMMETHOD([], HRESULT, "SetProcessingPeriod", (["in"], wintypes.LPCWSTR, "pszDeviceName"), (["in"], ctypes.POINTER(ctypes.c_int64), "pmftDefault")),
                    COMMETHOD([], HRESULT, "GetShareMode", (["in"], wintypes.LPCWSTR, "pszDeviceName"), (["out"], ctypes.c_void_p, "pMode")),
                    COMMETHOD([], HRESULT, "SetShareMode", (["in"], wintypes.LPCWSTR, "pszDeviceName"), (["in"], ctypes.c_void_p, "pMode")),
                    COMMETHOD([], HRESULT, "GetPropertyValue", (["in"], wintypes.LPCWSTR, "pszDeviceName"), (["in"], ctypes.c_void_p, "key"), (["out"], ctypes.c_void_p, "pv")),
                    COMMETHOD([], HRESULT, "SetPropertyValue", (["in"], wintypes.LPCWSTR, "pszDeviceName"), (["in"], ctypes.c_void_p, "key"), (["in"], ctypes.c_void_p, "pv")),
                    COMMETHOD([], HRESULT, "SetDefaultEndpoint", (["in"], wintypes.LPCWSTR, "pszDeviceName"), (["in"], wintypes.DWORD, "role")),
                    COMMETHOD([], HRESULT, "SetEndpointVisibility", (["in"], wintypes.LPCWSTR, "pszDeviceName"), (["in"], wintypes.BOOL, "bVisible")),
                ]

            policy = comtypes.CoCreateInstance(GUID("{870af99c-171d-4f9e-af0d-e63df40c2bc9}"), _IPolicyConfig)
            for role in (0, 1, 2):
                policy.SetDefaultEndpoint(target.id, role)

            short_name = self._short_audio_name(target.FriendlyName)
            self._current_audio_label = short_name
            return short_name
        except Exception as exc:
            logger.warning("Erro alternando saida de audio: %s", exc)
            self.send_hotkey(["win", "ctrl", "v"])
            return self._current_audio_label

    # --- Janelas: Reunioes & Apps de IA ---
    def _find_window(self, keywords: tuple[str, ...]) -> int | None:
        if not self._is_win:
            return None
        user32 = ctypes.windll.user32
        found: list[int] = []

        @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
        def enum_cb(hwnd: int, _lparam: int) -> bool:
            if not user32.IsWindowVisible(hwnd):
                return True
            length = user32.GetWindowTextLengthW(hwnd)
            if length == 0:
                return True
            buf = ctypes.create_unicode_buffer(length + 1)
            user32.GetWindowTextW(hwnd, buf, length + 1)
            title = buf.value.lower()
            if any(k in title for k in keywords):
                found.append(hwnd)
                return False
            return True

        user32.EnumWindows(enum_cb, 0)
        return found[0] if found else None

    def _focus_hwnd(self, hwnd: int) -> None:
        if not self._is_win:
            return
        user32 = ctypes.windll.user32
        SW_RESTORE = 9
        if user32.IsIconic(hwnd):
            user32.ShowWindow(hwnd, SW_RESTORE)
        user32.SetForegroundWindow(hwnd)
        time.sleep(0.12)

    def _resolve_meeting_app(self, preferred: str) -> tuple[str, int | None]:
        order = [preferred] if preferred in MEETING_PATTERNS else ["meet", "teams", "zoom"]
        for app in order:
            hwnd = self._find_window(MEETING_PATTERNS[app])
            if hwnd:
                return app, hwnd
        return (preferred if preferred in MEETING_PATTERNS else "meet"), None

    def meeting_toggle_hand(self, preferred: str = "auto") -> str:
        app, hwnd = self._resolve_meeting_app(preferred)
        if hwnd:
            self._focus_hwnd(hwnd)
        self.send_hotkey(MEETING_HAND_HOTKEYS[app])
        return app.capitalize()

    def meeting_toggle_camera(self, preferred: str = "auto") -> str:
        app, hwnd = self._resolve_meeting_app(preferred)
        if hwnd:
            self._focus_hwnd(hwnd)
        self.send_hotkey(MEETING_CAM_HOTKEYS[app])
        return app.capitalize()

    def focus_ai_app(self, target: str) -> str:
        kw_map = {
            "antigravity": ("antigravity", "visual studio code"),
            "deepseek": ("deepseek",),
            "claude": ("claude",),
        }
        keywords = kw_map.get(target, ("antigravity",))
        hwnd = self._find_window(keywords)
        if hwnd:
            self._focus_hwnd(hwnd)
            return f"Foco: {target.capitalize()}"

        url = self._app_urls.get(target)
        if url:
            webbrowser.open(url)
            return f"Abrindo {target.capitalize()}"
        return f"{target.capitalize()} nao aberto"

    def send_agent_command(self, action: str) -> str:
        if action == "focus_antigravity":
            return self.focus_ai_app("antigravity")
        if action == "focus_deepseek":
            return self.focus_ai_app("deepseek")
        if action == "focus_claude":
            return self.focus_ai_app("claude")
        if action == "send_continue":
            self.copy_or_paste_text("Continue.", paste=True)
            time.sleep(0.05)
            self.send_hotkey(["enter"])
            return "Enviado: Continue"
        if action == "send_stop":
            self.send_hotkey(["esc"])
            return "Enviado: Parar (Esc)"
        return "Acao concluida"

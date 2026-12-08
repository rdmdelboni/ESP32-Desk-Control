from __future__ import annotations

import json
import logging
import threading
import time
from typing import Any, Callable

import serial
from serial.tools import list_ports

logger = logging.getLogger(__name__)

ESP32_PORT_HINTS = (
    "cp210",
    "ch340",
    "ch9102",
    "silicon labs",
    "usb-serial",
    "esp32",
    "ftdi",
    "usb serial",
)


def detect_esp32_port() -> str | None:
    ports = list(list_ports.comports())
    for p in ports:
        desc = f"{p.description or ''} {p.manufacturer or ''} {p.hwid or ''}".lower()
        if any(hint in desc for hint in ESP32_PORT_HINTS):
            return p.device
    if len(ports) == 1:
        return ports[0].device
    return None


class SerialBridge:
    """Conexao NDJSON bidirecional thread-safe com reconexao automatica."""

    def __init__(
        self,
        port: str,
        baudrate: int,
        on_message: Callable[[dict[str, Any]], None],
        on_connect: Callable[[], None] | None = None,
    ) -> None:
        self.configured_port = port
        self.baudrate = baudrate
        self.on_message = on_message
        self.on_connect = on_connect

        self._ser: serial.Serial | None = None
        self._write_lock = threading.Lock()
        self._stop_event = threading.Event()
        self._thread: threading.Thread | None = None

    @property
    def is_connected(self) -> bool:
        return self._ser is not None and self._ser.is_open

    def start(self) -> None:
        self._stop_event.clear()
        self._thread = threading.Thread(target=self._run_loop, name="serial-bridge", daemon=True)
        self._thread.start()

    def stop(self) -> None:
        self._stop_event.set()
        self._close_serial()
        if self._thread and self._thread.is_alive():
            self._thread.join(timeout=2.0)

    def send(self, payload: dict[str, Any]) -> bool:
        raw = (json.dumps(payload, ensure_ascii=False, separators=(",", ":")) + "\n").encode("utf-8")
        with self._write_lock:
            if not self.is_connected or self._ser is None:
                return False
            try:
                self._ser.write(raw)
                self._ser.flush()
                return True
            except serial.SerialException as exc:
                logger.warning("Erro ao escrever na serial: %s", exc)
                self._close_serial()
                return False

    def _close_serial(self) -> None:
        ser = self._ser
        self._ser = None
        if ser is not None:
            try:
                ser.close()
            except Exception:
                pass

    def _resolve_port(self) -> str | None:
        if self.configured_port.lower() != "auto":
            return self.configured_port
        return detect_esp32_port()

    def _run_loop(self) -> None:
        while not self._stop_event.is_set():
            if not self.is_connected:
                target = self._resolve_port()
                if not target:
                    time.sleep(1.5)
                    continue
                try:
                    self._ser = serial.Serial(target, self.baudrate, timeout=0.25)
                    logger.info("ESP32 conectado em %s (%d baud)", target, self.baudrate)
                    time.sleep(0.5)
                    if self.on_connect:
                        self.on_connect()
                except serial.SerialException as exc:
                    logger.debug("Falha ao abrir %s: %s", target, exc)
                    self._close_serial()
                    time.sleep(1.5)
                    continue

            try:
                assert self._ser is not None
                line = self._ser.readline()
                if not line:
                    continue
                text = line.decode("utf-8", errors="ignore").strip()
                if not text or not text.startswith("{"):
                    continue
                msg = json.loads(text)
                if isinstance(msg, dict):
                    self.on_message(msg)
            except json.JSONDecodeError:
                logger.debug("Linha serial ignorada (JSON invalido)")
            except serial.SerialException as exc:
                logger.warning("Conexao serial perdida: %s", exc)
                self._close_serial()
                time.sleep(1.0)
            except Exception as exc:
                logger.exception("Erro inesperado ao processar mensagem serial: %s", exc)

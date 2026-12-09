from __future__ import annotations

import logging
import threading
import time
from typing import Any, Callable

import numpy as np

logger = logging.getLogger(__name__)

NUM_BANDS = 16
_BAND_EDGES_HZ = np.geomspace(40.0, 14000.0, NUM_BANDS + 1)
_TILT_WEIGHTS = np.array([1.0 + 0.14 * i for i in range(NUM_BANDS)], dtype=np.float32)


def encode_bands_hex(bands: list[int]) -> str:
    """Codifica 16 bandas (0..255) em uma string hexadecimal de 32 caracteres."""
    padded = list(bands[:NUM_BANDS])
    if len(padded) < NUM_BANDS:
        padded.extend([0] * (NUM_BANDS - len(padded)))
    return "".join(f"{max(0, min(255, int(v))):02X}" for v in padded)


def compute_spectrum_frame(
    samples: np.ndarray,
    sample_rate: int,
    prev_bass_avg: float,
    allow_beat: bool = True,
) -> tuple[list[int], int, bool, float]:
    """Calcula 16 bandas logaritmicas (0..255), RMS e deteccao de batida."""
    arr = np.asarray(samples, dtype=np.float32).reshape(-1)
    n = arr.size
    if n < 32 or sample_rate <= 0:
        return [0] * NUM_BANDS, 0, False, prev_bass_avg * 0.9

    rms_raw = float(np.sqrt(np.mean(arr * arr)))
    if rms_raw < 1e-4:
        return [0] * NUM_BANDS, 0, False, prev_bass_avg * 0.9

    window = np.hanning(n).astype(np.float32)
    spectrum = np.abs(np.fft.rfft(arr * window))
    # Normaliza pela soma da janela (~0.5 * n para seno puro de pico 1.0)
    norm_factor = max(1.0, float(np.sum(window)) * 0.5)
    mags = spectrum / norm_factor
    max_bin = mags.size

    bands: list[int] = []
    for i in range(NUM_BANDS):
        lo_hz = float(_BAND_EDGES_HZ[i])
        hi_hz = float(_BAND_EDGES_HZ[i + 1])
        lo_bin = max(1, int(np.floor(lo_hz * n / sample_rate)))
        hi_bin = max(lo_bin + 1, int(np.ceil(hi_hz * n / sample_rate)))
        lo_bin = min(lo_bin, max_bin - 1)
        hi_bin = min(max_bin, max(lo_bin + 1, hi_bin))

        band_mag = float(np.max(mags[lo_bin:hi_bin]))
        if band_mag < 6e-4:
            band_mag = 0.0
        scaled = np.sqrt(max(0.0, band_mag * float(_TILT_WEIGHTS[i]))) * 255.0
        bands.append(max(0, min(255, int(round(scaled)))))

    rms = min(255, max(0, int(round((rms_raw ** 0.65) * 420.0))))

    bass_energy = float(sum(bands[:3])) / 3.0
    next_bass_avg = 0.85 * prev_bass_avg + 0.15 * bass_energy
    beat = (
        allow_beat
        and (bass_energy > max(55.0, prev_bass_avg * 1.40))
        and ((bass_energy - prev_bass_avg) > 22.0)
    )
    return bands, rms, beat, next_bass_avg


class AudioVisualizer:
    """Captura audio do Windows via WASAPI Loopback e envia quadros FFT via serial."""

    def __init__(self, send_fn: Callable[[dict[str, Any]], Any], fps: int = 25) -> None:
        self._send_fn = send_fn
        self._fps = max(5, min(60, fps))
        self._stop_event = threading.Event()
        self._active_event = threading.Event()
        self._active = False
        self._device_dirty = False
        self._lock = threading.Lock()
        self._thread: threading.Thread | None = None

        self._latest_samples: np.ndarray | None = None
        self._latest_ts: float = 0.0
        self._sample_rate: int = 48000
        self._channels: int = 2

    def start(self) -> None:
        if self._thread and self._thread.is_alive():
            return
        self._stop_event.clear()
        self._thread = threading.Thread(target=self._run_loop, name="audio-vis", daemon=True)
        self._thread.start()

    def stop(self) -> None:
        self._stop_event.set()
        self._active_event.set()
        if self._thread and self._thread.is_alive():
            self._thread.join(timeout=2.0)

    def set_active(self, active: bool) -> None:
        with self._lock:
            changed = self._active != active
            self._active = active
            if active:
                self._active_event.set()
            else:
                self._active_event.clear()
        if changed:
            logger.debug("AudioVisualizer ativo=%s", active)

    def notify_device_changed(self) -> None:
        with self._lock:
            self._device_dirty = True

    def _run_loop(self) -> None:
        pa = None
        stream = None
        current_dev_key: tuple[int, str] | None = None
        bass_avg = 0.0
        agc_peak = 0.25
        last_beat_ts = 0.0
        last_dev_check = 0.0
        zero_frames_sent = 0
        frame_interval = 1.0 / float(self._fps)

        def close_stream() -> None:
            nonlocal stream, pa, current_dev_key
            if stream is not None:
                try:
                    stream.stop_stream()
                    stream.close()
                except Exception:
                    pass
                stream = None
            if pa is not None:
                try:
                    pa.terminate()
                except Exception:
                    pass
                pa = None
            current_dev_key = None

        def open_loopback_stream() -> bool:
            nonlocal stream, pa, current_dev_key
            close_stream()
            try:
                import pyaudiowpatch as pyaudio  # type: ignore[import-untyped]
            except Exception as exc:
                logger.warning("pyaudiowpatch indisponivel: %s", exc)
                return False

            try:
                pa = pyaudio.PyAudio()
                dev = pa.get_default_wasapi_loopback()
                dev_idx = int(dev["index"])
                dev_name = str(dev.get("name", ""))
                channels = max(1, int(dev.get("maxInputChannels", 2)))
                rate = int(round(float(dev.get("defaultSampleRate", 48000))))

                with self._lock:
                    self._channels = channels
                    self._sample_rate = rate
                    self._latest_samples = None
                    self._latest_ts = 0.0

                def audio_cb(in_data: bytes, _frame_count: int, _time_info: dict[str, Any], _status: int) -> tuple[None, int]:
                    if not in_data:
                        return (None, pyaudio.paContinue)
                    pcm = np.frombuffer(in_data, dtype=np.int16).astype(np.float32) / 32768.0
                    if channels > 1:
                        usable = (pcm.size // channels) * channels
                        if usable <= 0:
                            return (None, pyaudio.paContinue)
                        pcm = pcm[:usable].reshape(-1, channels).mean(axis=1)
                    with self._lock:
                        self._latest_samples = pcm
                        self._latest_ts = time.monotonic()
                    return (None, pyaudio.paContinue)

                stream = pa.open(
                    format=pyaudio.paInt16,
                    channels=channels,
                    rate=rate,
                    input=True,
                    input_device_index=dev_idx,
                    frames_per_buffer=1024,
                    stream_callback=audio_cb,
                )
                stream.start_stream()
                current_dev_key = (dev_idx, dev_name)
                logger.info("WASAPI loopback ativo: %s (%d Hz, %d ch)", dev_name, rate, channels)
                return True
            except Exception as exc:
                logger.debug("Falha abrindo WASAPI loopback: %s", exc)
                close_stream()
                return False

        try:
            while not self._stop_event.is_set():
                if not self._active:
                    close_stream()
                    bass_avg = 0.0
                    agc_peak = 0.25
                    zero_frames_sent = 0
                    self._active_event.wait(timeout=0.5)
                    continue

                now = time.monotonic()
                need_reopen = stream is None
                with self._lock:
                    if self._device_dirty:
                        self._device_dirty = False
                        need_reopen = True

                if not need_reopen and (now - last_dev_check) >= 2.5 and pa is not None:
                    last_dev_check = now
                    try:
                        dev = pa.get_default_wasapi_loopback()
                        dev_key = (int(dev["index"]), str(dev.get("name", "")))
                        if dev_key != current_dev_key:
                            need_reopen = True
                    except Exception:
                        need_reopen = True

                if need_reopen:
                    last_dev_check = now
                    if not open_loopback_stream():
                        self._stop_event.wait(1.0)
                        continue

                with self._lock:
                    samples = self._latest_samples
                    sample_ts = self._latest_ts
                    sample_rate = self._sample_rate

                if samples is not None and (now - sample_ts) < 0.12:
                    chunk_rms = float(np.sqrt(np.mean(samples * samples)))
                    if chunk_rms >= 1.5e-4:
                        chunk_peak = float(np.max(np.abs(samples)))
                        if chunk_peak > agc_peak:
                            agc_peak = chunk_peak
                        else:
                            agc_peak = agc_peak * 0.985 + chunk_peak * 0.015
                        agc_peak = max(0.06, agc_peak)
                        agc_gain = min(5.5, max(1.0, 0.72 / agc_peak))
                        norm_samples = np.clip(samples * agc_gain, -1.0, 1.0)
                    else:
                        agc_peak = max(0.10, agc_peak * 0.96)
                        norm_samples = samples

                    allow_beat = (now - last_beat_ts) >= 0.18
                    bands, rms, beat, bass_avg = compute_spectrum_frame(
                        samples=norm_samples,
                        sample_rate=sample_rate,
                        prev_bass_avg=bass_avg,
                        allow_beat=allow_beat,
                    )
                else:
                    bands = [0] * NUM_BANDS
                    rms = 0
                    beat = False
                    bass_avg *= 0.9

                if rms == 0 and not any(bands):
                    if zero_frames_sent < 2:
                        self._send_fn({"t": "vis", "b": "00" * NUM_BANDS, "rms": 0, "beat": 0})
                        zero_frames_sent += 1
                else:
                    zero_frames_sent = 0
                    if beat:
                        last_beat_ts = now
                    self._send_fn(
                        {
                            "t": "vis",
                            "b": encode_bands_hex(bands),
                            "rms": rms,
                            "beat": 1 if beat else 0,
                        }
                    )

                elapsed = time.monotonic() - now
                sleep_s = max(0.005, frame_interval - elapsed)
                self._stop_event.wait(sleep_s)
        finally:
            close_stream()

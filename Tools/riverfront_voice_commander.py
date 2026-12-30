"""100% Local GPU Voice Command Service for ModernCombatRTS (TITAN RTX / faster-whisper).

Listens for PTT_START / PTT_STOP / PING packets from UE5 on 127.0.0.1:17772,
captures 16 kHz mono PCM16 audio via Windows winmm.dll (zero pip dependencies),
transcribes locally on CUDA via faster-whisper (~150-250 ms), parses grid orders
deterministically via Tools/riverfront_voice_parser.py, and sends JSON orders back
to UE5 on 127.0.0.1:17771.

Usage:
  Intermediate/RiverfrontMortarSound/env/Scripts/python.exe Tools/riverfront_voice_commander.py
  ... --send-text "Alpha 1, take and hold grid 24 31"   # Send a test order directly to UE5
  ... --transcribe-wav path/to/clip.wav                 # Test local GPU Whisper + parser offline
"""

from __future__ import annotations

import argparse
import ctypes
import json
import socket
import sys
import threading
import time
import wave
from pathlib import Path

import numpy as np

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from riverfront_voice_parser import WHISPER_INITIAL_PROMPT, parse_voice_order

UE_RX_ADDR = ("127.0.0.1", 17771)  # UE5 listens here
DAEMON_RX_ADDR = ("127.0.0.1", 17772)  # Daemon listens here
SAMPLE_RATE = 16_000


class WinMMRecorder:
    """Zero-dependency Windows 16 kHz mono PCM16 microphone recorder using winmm.dll."""

    WAVE_FORMAT_PCM = 1
    WAVE_MAPPER = 0xFFFFFFFF
    WHDR_DONE = 0x00000001

    class WAVEFORMATEX(ctypes.Structure):
        _fields_ = [
            ("wFormatTag", ctypes.c_ushort),
            ("nChannels", ctypes.c_ushort),
            ("nSamplesPerSec", ctypes.c_uint),
            ("nAvgBytesPerSec", ctypes.c_uint),
            ("nBlockAlign", ctypes.c_ushort),
            ("wBitsPerSample", ctypes.c_ushort),
            ("cbSize", ctypes.c_ushort),
        ]

    class WAVEHDR(ctypes.Structure):
        _fields_ = [
            ("lpData", ctypes.c_char_p),
            ("dwBufferLength", ctypes.c_uint),
            ("dwBytesRecorded", ctypes.c_uint),
            ("dwUser", ctypes.c_size_t),
            ("dwFlags", ctypes.c_uint),
            ("dwLoops", ctypes.c_uint),
            ("lpNext", ctypes.c_void_p),
            ("reserved", ctypes.c_size_t),
        ]

    def __init__(self, sample_rate: int = SAMPLE_RATE, chunk_ms: int = 100) -> None:
        self.sample_rate = sample_rate
        self.chunk_bytes = int(sample_rate * 2 * chunk_ms / 1000)
        self._winmm = ctypes.windll.winmm
        self._stop_evt = threading.Event()
        self._thread: threading.Thread | None = None
        self._chunks: list[bytes] = []
        self._lock = threading.Lock()
        self.last_error: str = ""

    def device_count(self) -> int:
        return int(self._winmm.waveInGetNumDevs())

    def start(self) -> bool:
        self.last_error = ""
        if self.device_count() <= 0:
            self.last_error = "No Windows microphone detected — plug in or enable a mic"
            return False
        if self._thread and self._thread.is_alive():
            return True
        with self._lock:
            self._chunks.clear()
        self._stop_evt.clear()
        self._thread = threading.Thread(target=self._record_loop, daemon=True)
        self._thread.start()
        return True

    def stop(self) -> np.ndarray:
        self._stop_evt.set()
        if self._thread:
            self._thread.join(timeout=2.0)
            self._thread = None
        with self._lock:
            raw = b"".join(self._chunks)
            self._chunks.clear()
        if not raw:
            return np.zeros(0, dtype=np.float32)
        pcm = np.frombuffer(raw, dtype="<i2").astype(np.float32) / 32768.0
        return pcm

    def _record_loop(self) -> None:
        hwave = ctypes.c_void_p()
        wfx = self.WAVEFORMATEX(
            self.WAVE_FORMAT_PCM, 1, self.sample_rate, self.sample_rate * 2, 2, 16, 0
        )
        rc = self._winmm.waveInOpen(
            ctypes.byref(hwave), self.WAVE_MAPPER, ctypes.byref(wfx), 0, 0, 0
        )
        if rc != 0:
            self.last_error = f"waveInOpen failed (code={rc})"
            return
        num_bufs = 4
        raw_bufs = [ctypes.create_string_buffer(self.chunk_bytes) for _ in range(num_bufs)]
        hdrs = []
        for buf in raw_bufs:
            hdr = self.WAVEHDR()
            hdr.lpData = ctypes.cast(buf, ctypes.c_char_p)
            hdr.dwBufferLength = self.chunk_bytes
            self._winmm.waveInPrepareHeader(hwave, ctypes.byref(hdr), ctypes.sizeof(hdr))
            self._winmm.waveInAddBuffer(hwave, ctypes.byref(hdr), ctypes.sizeof(hdr))
            hdrs.append(hdr)
        self._winmm.waveInStart(hwave)
        try:
            while not self._stop_evt.is_set():
                for buf, hdr in zip(raw_bufs, hdrs):
                    if hdr.dwFlags & self.WHDR_DONE:
                        if hdr.dwBytesRecorded > 0:
                            with self._lock:
                                self._chunks.append(buf.raw[: hdr.dwBytesRecorded])
                        hdr.dwFlags &= ~self.WHDR_DONE
                        hdr.dwBytesRecorded = 0
                        self._winmm.waveInAddBuffer(hwave, ctypes.byref(hdr), ctypes.sizeof(hdr))
                time.sleep(0.015)
        finally:
            self._winmm.waveInStop(hwave)
            self._winmm.waveInReset(hwave)
            for buf, hdr in zip(raw_bufs, hdrs):
                if hdr.dwBytesRecorded > 0:
                    with self._lock:
                        self._chunks.append(buf.raw[: hdr.dwBytesRecorded])
                self._winmm.waveInUnprepareHeader(hwave, ctypes.byref(hdr), ctypes.sizeof(hdr))
            self._winmm.waveInClose(hwave)


def load_whisper(model_name: str, use_cpu: bool):
    from faster_whisper import WhisperModel
    import torch

    device = "cpu" if use_cpu or not torch.cuda.is_available() else "cuda"
    compute = "int8" if device == "cpu" else "float16"
    print(f"[VOICE] Loading faster-whisper '{model_name}' on {device} ({compute})...", flush=True)
    t0 = time.perf_counter()
    model = WhisperModel(model_name, device=device, compute_type=compute)
    print(f"[VOICE] Ready in {time.perf_counter() - t0:.2f}s (local GPU, zero cloud cost).", flush=True)
    return model


def transcribe_audio(model, audio_f32: np.ndarray) -> tuple[str, float]:
    t0 = time.perf_counter()
    segments, _info = model.transcribe(
        audio_f32,
        language="en",
        beam_size=3,
        vad_filter=True,
        initial_prompt=WHISPER_INITIAL_PROMPT,
        condition_on_previous_text=False,
    )
    text = " ".join(seg.text.strip() for seg in segments).strip()
    return text, (time.perf_counter() - t0) * 1000.0


def load_wav_16k_mono(wav_path: Path) -> np.ndarray:
    from scipy.signal import resample_poly

    with wave.open(str(wav_path), "rb") as wf:
        ch, sw, sr, nf = wf.getnchannels(), wf.getsampwidth(), wf.getframerate(), wf.getnframes()
        raw = wf.readframes(nf)
    if sw != 2:
        raise ValueError(f"Expected 16-bit PCM WAV, got sampwidth={sw}")
    data = np.frombuffer(raw, dtype="<i2").astype(np.float32) / 32768.0
    if ch > 1:
        data = data.reshape(-1, ch).mean(axis=1)
    if sr != SAMPLE_RATE:
        g = int(np.gcd(sr, SAMPLE_RATE))
        data = resample_poly(data, SAMPLE_RATE // g, sr // g).astype(np.float32)
    return data


def send_udp_json(sock: socket.socket, payload: dict[str, object]) -> None:
    encoded = json.dumps(payload, ensure_ascii=False).encode("utf-8")
    sock.sendto(encoded, UE_RX_ADDR)


def main() -> None:
    parser = argparse.ArgumentParser(description="Local TITAN RTX Voice Commander for ModernCombatRTS")
    parser.add_argument("--model", default="small.en", help="faster-whisper model name (default: small.en; also try distil-large-v3)")
    parser.add_argument("--cpu", action="store_true", help="Force CPU inference instead of CUDA")
    parser.add_argument("--send-text", default="", help="Parse one text order and send directly to UE5 over UDP, then exit")
    parser.add_argument("--transcribe-wav", default="", help="Transcribe a WAV file locally via faster-whisper + parse order, then exit")
    args = parser.parse_args()

    if args.send_text:
        order = parse_voice_order(args.send_text)
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        send_udp_json(sock, order.to_dict())
        print(f"SENT_ORDER {json.dumps(order.to_dict())}", flush=True)
        return

    model = load_whisper(args.model, args.cpu)

    if args.transcribe_wav:
        audio = load_wav_16k_mono(Path(args.transcribe_wav))
        transcript, ms = transcribe_audio(model, audio)
        order = parse_voice_order(transcript)
        print(f"WAV_TRANSCRIBE ms={ms:.0f} transcript={transcript!r}", flush=True)
        print(f"WAV_PARSED {json.dumps(order.to_dict())}", flush=True)
        return

    recorder = WinMMRecorder(SAMPLE_RATE)
    rx = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    rx.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    rx.bind(DAEMON_RX_ADDR)
    rx.settimeout(0.25)

    mics = recorder.device_count()
    print(f"[VOICE] Listening on {DAEMON_RX_ADDR[0]}:{DAEMON_RX_ADDR[1]} -> UE5 {UE_RX_ADDR[0]}:{UE_RX_ADDR[1]} (mics={mics})", flush=True)
    if mics == 0:
        print("[VOICE] WARNING: No Windows recording device detected yet. Plug in a mic — PTT auto-opens on key press.", flush=True)
    print("[VOICE] Hold [~], [Mouse4], or [F6] in ModernCombatRTS to transmit grid orders. Press Ctrl+C to stop.", flush=True)

    send_udp_json(rx, {"action": "status", "transcript": "Voice Net Online"})
    try:
        while True:
            try:
                data, _addr = rx.recvfrom(4096)
            except socket.timeout:
                continue
            try:
                msg = json.loads(data.decode("utf-8", errors="ignore"))
            except json.JSONDecodeError:
                continue
            cmd = str(msg.get("cmd", "")).lower()
            if cmd == "ping":
                send_udp_json(rx, {"action": "status"})
            elif cmd == "ptt_start":
                if not recorder.start():
                    print(f"[VOICE] PTT_ERR: {recorder.last_error}", flush=True)
                    send_udp_json(rx, {"action": "status", "error": recorder.last_error})
                else:
                    print("[VOICE] PTT START (recording...)", flush=True)
            elif cmd == "ptt_stop":
                audio = recorder.stop()
                dur_s = len(audio) / float(SAMPLE_RATE)
                if dur_s < 0.22:
                    print(f"[VOICE] PTT STOP (too short: {dur_s:.2f}s)", flush=True)
                    send_udp_json(rx, {"action": "unknown", "error": "Transmission too short — hold PTT while speaking"})
                    continue
                peak = float(np.max(np.abs(audio)))
                if peak < 0.004:
                    print(f"[VOICE] PTT STOP (silent mic: peak={peak:.5f})", flush=True)
                    send_udp_json(rx, {"action": "unknown", "error": "No mic audio detected — check Windows input device"})
                    continue
                transcript, ms = transcribe_audio(model, audio)
                order = parse_voice_order(transcript)
                print(f"[VOICE] {dur_s:.2f}s -> {ms:.0f}ms | \"{transcript}\" -> {order.to_dict()}", flush=True)
                send_udp_json(rx, order.to_dict())
    except KeyboardInterrupt:
        print("\n[VOICE] Shutting down local voice commander.", flush=True)
    finally:
        recorder.stop()
        rx.close()


if __name__ == "__main__":
    main()

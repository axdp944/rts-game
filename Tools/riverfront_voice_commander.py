"""100% Local GPU Voice Command, AI Radio & Tactical Cortex Service for ModernCombatRTS.

Runs entirely locally on TITAN RTX (zero cloud cost):
  - Ears  : faster-whisper (small.en, CTranslate2 FP16, ~0.8 GB VRAM, ~180 ms)
  - Brain : Qwen3-4B-Instruct-2507 Q4_K_M via llama.cpp (~3.0 GB VRAM, ~450 ms, JSON schema)
  - Mouth : FasterQwen3TTS 1.7B-VoiceDesign (CUDA Graphs float16 streaming, ~470 ms TTFA)
            + locked voice personas & handset DSP from Tools/RiverfrontAudio/voice_profiles.json

Bidirectional localhost UDP with UE5:
  - Daemon Rx: 127.0.0.1:17772 (ping, ptt_start, ptt_stop, state_sync, order_result, tactical_trigger)
  - UE5 Rx   : 127.0.0.1:17771 (single orders, batch orders, radio_caption, status)

Usage:
  Intermediate/RiverfrontMortarSound/env/Scripts/python.exe Tools/riverfront_voice_commander.py
  ... --tts kokoro           # Ultra-low-VRAM TTS fallback (0.7 GB, ~176 ms)
  ... --no-llm               # Deterministic parser + radio templates only
  ... --send-text "Alpha 1, take and hold grid 14 12"
  ... --test-reply "Actual, Alpha 1, solid copy grid 14 12, moving to the treeline now. Out."
"""

from __future__ import annotations

import argparse
import ctypes
import json
import re
import socket
import sys
import threading
import time
import wave
from pathlib import Path
from typing import Any

import numpy as np

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from riverfront_radio_tts import RealtimeRadioSpeaker  # noqa: E402
from riverfront_tactical_brain import TacticalBrain, pick_ack_bank_intent  # noqa: E402
from riverfront_voice_parser import WHISPER_INITIAL_PROMPT, parse_voice_order  # noqa: E402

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
        return np.frombuffer(raw, dtype="<i2").astype(np.float32) / 32768.0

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
    # Warm up cuDNN/CTranslate2 kernels once at boot so the first PTT call hits ~160 ms instead of ~2-3s cold start!
    tw = time.perf_counter()
    warm_audio = np.zeros(int(SAMPLE_RATE * 0.6), dtype=np.float32)
    _ = list(model.transcribe(warm_audio, language="en", beam_size=1, vad_filter=False, condition_on_previous_text=False)[0])
    print(
        f"[VOICE] Whisper ready in {time.perf_counter() - t0:.2f}s "
        f"(warmed in {time.perf_counter() - tw:.2f}s, local {device.upper()}, zero cloud cost).",
        flush=True,
    )
    return model


def has_spoken_words(transcript: str) -> bool:
    """True only when Whisper heard actual alphanumeric speech (ignores empty/punctuation/ambient clicks)."""
    cleaned = re.sub(r"[^A-Za-z0-9]+", " ", (transcript or "")).strip()
    return len(cleaned) >= 2


def transcribe_audio(model, audio_f32: np.ndarray) -> tuple[str, float]:
    t0 = time.perf_counter()
    segments, _info = model.transcribe(
        audio_f32,
        language="en",
        beam_size=1,
        vad_filter=False,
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


class VoiceCommanderService:
    """Coordinates STT, Qwen3-4B Tactical Brain, streaming Qwen3-TTS, and UE5 UDP traffic."""

    def __init__(self, whisper_model, brain: TacticalBrain, speaker: RealtimeRadioSpeaker, sock: socket.socket) -> None:
        self.whisper = whisper_model
        self.brain = brain
        self.speaker = speaker
        self.sock = sock
        self._sock_lock = threading.Lock()
        self._state_lock = threading.Lock()
        self._state: dict[str, Any] = {}
        self._last_llm_reply_at: float = 0.0
        self._brain_lock = threading.Lock()

    def send_udp(self, payload: dict[str, Any]) -> None:
        encoded = json.dumps(payload, ensure_ascii=False).encode("utf-8")
        with self._sock_lock:
            try:
                self.sock.sendto(encoded, UE_RX_ADDR)
            except OSError:
                pass  # UE5 not listening yet or restarting; ignore ICMP unreachable cleanly

    def snapshot_state(self) -> dict[str, Any]:
        with self._state_lock:
            return dict(self._state)

    def update_state(self, new_state: dict[str, Any]) -> None:
        with self._state_lock:
            self._state = new_state

    def is_ue_radio_busy(self) -> bool:
        with self._state_lock:
            return bool(self._state.get("radio_busy", False) or self._state.get("paused", False))

    def on_radio_start(self, callsign: str, caption: str, est_dur: float, urgent: bool) -> None:
        self.send_udp({
            "action": "radio_caption",
            "callsign": callsign,
            "caption": caption,
            "duration": round(est_dur, 2),
            "urgent": urgent,
        })

    def handle_transcript_async(self, transcript: str, dur_s: float, stt_ms: float) -> None:
        threading.Thread(
            target=self._process_transcript,
            args=(transcript, dur_s, stt_ms),
            daemon=True,
        ).start()

    def _process_transcript(self, transcript: str, dur_s: float, stt_ms: float) -> None:
        state = self.snapshot_state()
        det = parse_voice_order(transcript, state=state)
        det_ok = (det.action != "unknown" and not det.error)

        if self.brain.needs_llm_interpretation(transcript, det_ok):
            with self._brain_lock:
                dec = self.brain.interpret_commander_call(transcript, state, fallback_callsign=det.callsign)
            print(
                f"[VOICE+BRAIN] {dur_s:.2f}s stt={stt_ms:.0f}ms llm={dec.latency_ms:.0f}ms | "
                f"\"{transcript}\" -> orders={len(dec.orders)} reply=({dec.reply_unit}) \"{dec.radio_reply}\"",
                flush=True,
            )
            if dec.orders:
                self._last_llm_reply_at = time.monotonic()
                if len(dec.orders) == 1:
                    o = dict(dec.orders[0])
                    o["transcript"] = transcript
                    # Prefer instant (<20 ms, 0% GPU) pre-baked ack via UE5 order_result for routine single-unit orders!
                    use_bank = self.speaker.has_prebaked_for_order(
                        str(o.get("callsign", "")), str(o.get("action", "")), str(o.get("feature", "")),
                    )
                    if use_bank or not dec.radio_reply:
                        o["skip_readback"] = False
                        self.send_udp(o)
                    else:
                        o["skip_readback"] = True
                        self.speaker.speak(
                            dec.reply_unit, dec.radio_reply, urgent=dec.urgent, priority=2,
                            on_audio_ready=lambda payload=o: self.send_udp(payload),
                        )
                else:
                    batch_payload = {
                        "action": "batch",
                        "source": "commander",
                        "transcript": transcript,
                        "skip_readback": bool(dec.radio_reply),
                        "orders": dec.orders,
                    }
                    if dec.radio_reply:
                        # Synchronize UE5 execution with first audio packet so squads never act seconds before replying!
                        self.speaker.speak(
                            dec.reply_unit, dec.radio_reply, urgent=dec.urgent, priority=2,
                            on_audio_ready=lambda payload=batch_payload: self.send_udp(payload),
                        )
                    else:
                        self.send_udp(batch_payload)
                return
            if dec.radio_reply:
                # Pure SitRep / conversational radio exchange (zero unit orders needed!)
                self.send_udp({
                    "action": "status",
                    "transcript": f"\"{transcript}\" -> {dec.reply_unit}: {dec.radio_reply}",
                })
                self.speaker.speak(dec.reply_unit, dec.radio_reply, urgent=dec.urgent, priority=2)
                return

        # Fast deterministic path (<1 ms): UE5 validates, executes, and sends back `order_result` for spoken readback!
        payload = det.to_dict()
        print(f"[VOICE] {dur_s:.2f}s stt={stt_ms:.0f}ms | \"{transcript}\" -> {payload}", flush=True)
        self.send_udp(payload)

    def handle_order_result_async(self, event: dict[str, Any]) -> None:
        if event.get("skip_readback") and bool(event.get("ok", True)):
            return  # Multi-unit LLM reply already spoke cleanly (still speak if UE5 refused an order!)
        threading.Thread(target=self._process_order_result, args=(event,), daemon=True).start()

    def _process_order_result(self, event: dict[str, Any]) -> None:
        state = self.snapshot_state()
        # Instant (<20 ms, 0% GPU) locked Qwen3-1.7B pre-baked ack for routine orders!
        unit, bank_intent, bank_urgent = pick_ack_bank_intent(event, state)
        grid_lbl = str(event.get("grid", "")).strip()
        if bank_intent and self.speaker.speak_prebaked(unit, bank_intent, urgent=bank_urgent, grid_suffix=grid_lbl):
            return
        # Dynamic / nuanced replies (landmark fallbacks, specific refusals) use live Qwen3-4B + FasterQwen3TTS
        with self._brain_lock:
            dec = self.brain.craft_order_readback(event, state)
        if dec.radio_reply:
            self.speaker.speak(dec.reply_unit, dec.radio_reply, urgent=dec.urgent, priority=2)

    def handle_tactical_trigger_async(self, trigger: dict[str, Any]) -> None:
        threading.Thread(target=self._process_tactical_trigger, args=(trigger,), daemon=True).start()

    def _process_tactical_trigger(self, trigger: dict[str, Any]) -> None:
        state = self.snapshot_state()
        if state.get("paused"):
            return
        with self._brain_lock:
            dec = self.brain.evaluate_tactical_trigger(trigger, state)
        if dec is None:
            return
        print(
            f"[CORTEX] trigger={trigger.get('trigger')} unit={trigger.get('unit')} "
            f"mode={state.get('autonomy_mode','?')} llm={dec.latency_ms:.0f}ms -> "
            f"orders={len(dec.orders)} reply=\"{dec.radio_reply}\"",
            flush=True,
        )
        if dec.orders:
            self.send_udp({
                "action": "batch",
                "source": "autonomy",
                "skip_readback": True,
                "transcript": f"[CORTEX] {dec.reply_unit}: {dec.radio_reply}",
                "orders": dec.orders,
            })
        if dec.radio_reply:
            self.speaker.speak(dec.reply_unit, dec.radio_reply, urgent=dec.urgent, priority=1)


def _install_tee_log() -> None:
    """Mirror stdout/stderr to Intermediate/RiverfrontLLM/voice_commander.log for latency diagnostics."""
    log_path = TOOLS_DIR.parent / "Intermediate/RiverfrontLLM/voice_commander.log"
    try:
        log_path.parent.mkdir(parents=True, exist_ok=True)
        fp = log_path.open("w", encoding="utf-8", buffering=1)
    except OSError:
        return

    class _Tee:
        def __init__(self, orig):
            self._orig = orig
            self._at_line_start = True

        def write(self, data: str) -> int:
            self._orig.write(data)
            if data:
                for chunk in data.splitlines(keepends=True):
                    if self._at_line_start and chunk.strip():
                        fp.write(f"[{time.strftime('%H:%M:%S')}] ")
                    fp.write(chunk)
                    self._at_line_start = chunk.endswith("\n")
            return len(data)

        def flush(self) -> None:
            self._orig.flush()
            fp.flush()

    sys.stdout = _Tee(sys.stdout)  # type: ignore[assignment]
    sys.stderr = _Tee(sys.stderr)  # type: ignore[assignment]


def main() -> None:
    _install_tee_log()
    # Give voice daemon ABOVE_NORMAL Windows priority so foreground UE5 D3D12 doesn't starve CUDA STT/TTS
    try:
        ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x00008000)
    except Exception:
        pass
    parser = argparse.ArgumentParser(description="Local TITAN RTX Voice Commander, AI Radio & Tactical Cortex")
    parser.add_argument("--model", default="small.en", help="faster-whisper model name (default: small.en; also try distil-large-v3)")
    parser.add_argument("--cpu", action="store_true", help="Force CPU inference for faster-whisper")
    parser.add_argument("--tts", choices=("qwen3", "kokoro", "off"), default="qwen3", help="Streaming radio reply TTS engine (default: qwen3)")
    parser.add_argument("--no-llm", action="store_true", help="Disable local Qwen3-4B llama-server (deterministic parser + templates only)")
    parser.add_argument("--send-text", default="", help="Parse one text order and send directly to UE5 over UDP, then exit")
    parser.add_argument("--transcribe-wav", default="", help="Transcribe a WAV file locally via faster-whisper + parse order, then exit")
    parser.add_argument("--test-reply", default="", help="Speak one test radio line locally via streaming TTS + handset DSP, then exit")
    parser.add_argument("--test-unit", default="ALPHA 1", help="Callsign persona for --test-reply (default: ALPHA 1)")
    args = parser.parse_args()

    if args.send_text:
        order = parse_voice_order(args.send_text)
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sock.sendto(json.dumps(order.to_dict(), ensure_ascii=False).encode("utf-8"), UE_RX_ADDR)
        print(f"SENT_ORDER {json.dumps(order.to_dict())}", flush=True)
        return

    if args.test_reply:
        speaker = RealtimeRadioSpeaker(backend=args.tts)
        speaker.start()
        speaker.speak(args.test_unit, args.test_reply, urgent=False, priority=2)
        time.sleep(0.2)
        speaker._queue.join() if hasattr(speaker._queue, "join") else None
        speaker.stop()
        return

    whisper_model = load_whisper(args.model, args.cpu)

    if args.transcribe_wav:
        audio = load_wav_16k_mono(Path(args.transcribe_wav))
        transcript, ms = transcribe_audio(whisper_model, audio)
        order = parse_voice_order(transcript)
        print(f"WAV_TRANSCRIBE ms={ms:.0f} transcript={transcript!r}", flush=True)
        print(f"WAV_PARSED {json.dumps(order.to_dict())}", flush=True)
        return

    brain = TacticalBrain(enable_llm=not args.no_llm)
    brain.start()

    recorder = WinMMRecorder(SAMPLE_RATE)
    rx = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    rx.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    rx.bind(DAEMON_RX_ADDR)
    rx.settimeout(0.20)
    # Dedicated TX socket so Windows ICMP Port-Unreachable (WinError 10054) before UE5 starts never hits rx!
    tx = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

    service_holder: list[VoiceCommanderService] = []
    speaker = RealtimeRadioSpeaker(
        backend=args.tts,
        on_start=lambda c, t, d, u: service_holder[0].on_radio_start(c, t, d, u) if service_holder else None,
        is_busy_fn=lambda: service_holder[0].is_ue_radio_busy() if service_holder else False,
    )
    service = VoiceCommanderService(whisper_model, brain, speaker, tx)
    service_holder.append(service)
    speaker.start()

    mics = recorder.device_count()
    print(
        f"[VOICE] Online: STT={args.model} | Brain={'Qwen3-4B' if brain.is_llm_online else 'templates'} | "
        f"TTS={args.tts} | UDP {DAEMON_RX_ADDR[1]}->{UE_RX_ADDR[1]} (mics={mics})",
        flush=True,
    )
    if mics == 0:
        print("[VOICE] WARNING: No Windows recording device detected yet. Plug in a mic — PTT auto-opens on key press.", flush=True)
    print("[VOICE] Hold [~], [Mouse4], or [F6] in ModernCombatRTS to transmit. [F9] toggles Mission Command AI autonomy.", flush=True)

    service.send_udp({"action": "status", "transcript": "Voice Net & AI Radio Online"})
    try:
        while True:
            try:
                data, _addr = rx.recvfrom(16384)
            except (socket.timeout, ConnectionResetError):
                continue
            except OSError:
                time.sleep(0.05)
                continue
            try:
                msg = json.loads(data.decode("utf-8", errors="ignore"))
            except json.JSONDecodeError:
                continue
            cmd = str(msg.get("cmd", "")).lower()
            if cmd == "ping":
                service.send_udp({"action": "status"})
            elif cmd == "state_sync":
                service.update_state(msg)
            elif cmd == "order_result":
                if isinstance(msg.get("allies"), list):
                    service.update_state(msg)
                elif isinstance(msg.get("state"), dict):
                    service.update_state(msg["state"])
                service.handle_order_result_async(msg)
            elif cmd == "tactical_trigger":
                if isinstance(msg.get("allies"), list):
                    service.update_state(msg)
                elif isinstance(msg.get("state"), dict):
                    service.update_state(msg["state"])
                service.handle_tactical_trigger_async(msg)
            elif cmd == "ptt_start":
                if not recorder.start():
                    print(f"[VOICE] PTT_ERR: {recorder.last_error}", flush=True)
                    service.send_udp({"action": "status", "error": recorder.last_error})
                else:
                    print("[VOICE] PTT START (recording...)", flush=True)
            elif cmd == "ptt_stop":
                audio = recorder.stop()
                dur_s = len(audio) / float(SAMPLE_RATE)
                if dur_s < 0.28:
                    print(f"[VOICE] Ignored accidental PTT tap ({dur_s:.2f}s)", flush=True)
                    continue
                peak = float(np.max(np.abs(audio)))
                if peak < 0.004:
                    print(f"[VOICE] Ignored silent PTT ({dur_s:.2f}s, peak={peak:.5f})", flush=True)
                    continue
                transcript, ms = transcribe_audio(whisper_model, audio)
                if not has_spoken_words(transcript):
                    print(f"[VOICE] Ignored non-speech PTT ({dur_s:.2f}s, stt={ms:.0f}ms, raw={transcript!r})", flush=True)
                    continue
                service.handle_transcript_async(transcript, dur_s, ms)
    except KeyboardInterrupt:
        print("\n[VOICE] Shutting down local voice commander & AI radio.", flush=True)
    finally:
        recorder.stop()
        speaker.stop()
        brain.stop()
        rx.close()
        tx.close()


if __name__ == "__main__":
    main()

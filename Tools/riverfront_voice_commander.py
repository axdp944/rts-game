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
import os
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
from riverfront_tactical_brain import (  # noqa: E402
    TacticalBrain,
    build_tf_contact_chatter,
    build_tf_field_report_chatter,
    build_tf_order_chatter,
    pick_ack_bank_intent,
    pick_cortex_ack_intent,
    pick_task_force_ack_intent,
    validate_orders_against_live_state,
)
from riverfront_voice_parser import (  # noqa: E402
    WHISPER_INITIAL_PROMPT,
    build_dynamic_whisper_prompt,
    find_addressed_task_force,
    parse_voice_order,
)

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


def transcribe_audio(model, audio_f32: np.ndarray, prompt_text: str = WHISPER_INITIAL_PROMPT) -> tuple[str, float]:
    t0 = time.perf_counter()
    segments, _info = model.transcribe(
        audio_f32,
        language="en",
        beam_size=1,
        vad_filter=False,
        initial_prompt=prompt_text,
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

    def __init__(
        self,
        whisper_model,
        brain: TacticalBrain,
        speaker: RealtimeRadioSpeaker,
        sock: socket.socket,
        *,
        dynamic_dialogue: bool = False,
    ) -> None:
        self.whisper = whisper_model
        self.brain = brain
        self.speaker = speaker
        self.sock = sock
        self.dynamic_dialogue: bool = bool(dynamic_dialogue)
        self._sock_lock = threading.Lock()
        self._state_lock = threading.Lock()
        self._state: dict[str, Any] = {}
        self._last_llm_reply_at: float = 0.0
        self._brain_lock = threading.Lock()
        self._tf_click_seq: int = 0
        self._tf_trigger_seq: int = 0
        self._tuned_tf: str = ""
        self._last_tf_chatter_at: dict[str, float] = {}
        self._llm_latencies_ms: list[float] = []
        self._dyn_dialogue_calls: int = 0

    def is_brain_busy(self) -> bool:
        return self._brain_lock.locked()

    def record_llm_ms(self, ms: float) -> None:
        if ms > 0.0:
            self._llm_latencies_ms.append(ms)

    def perf_summary(self) -> str:
        n = len(self._llm_latencies_ms)
        avg_llm = (sum(self._llm_latencies_ms) / n) if n else 0.0
        max_llm = max(self._llm_latencies_ms) if n else 0.0
        return (
            f"mode={'DYNAMIC' if self.dynamic_dialogue else 'FAST'} "
            f"llm_calls={n} avg_llm={avg_llm:.0f}ms max_llm={max_llm:.0f}ms "
            f"dyn_dlg_calls={self._dyn_dialogue_calls} | TTS: {self.speaker.stats_summary()}"
        )

    def set_dynamic_dialogue(self, enabled: bool, source: str = "hotkey") -> None:
        flag = bool(enabled)
        if flag == self.dynamic_dialogue and source != "init":
            return
        self.dynamic_dialogue = flag
        print(
            f"[DIALOGUE-MODE] dynamic={'ON' if flag else 'OFF'} (source={source}) | {self.perf_summary()}",
            flush=True,
        )
        self.send_udp({
            "action": "status",
            "dynamic_dialogue": flag,
            "transcript": (
                "Dynamic Vocal Dialogue ON (live Qwen3-4B scripts + live Qwen3-TTS)"
                if flag
                else "Dynamic Vocal Dialogue FAST MODE (instant pre-baked acks)"
            ),
        })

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

    def sync_tuned_channel(self, tuned_tf: str) -> None:
        norm = (tuned_tf or "").strip().upper()
        if norm != self._tuned_tf:
            self._tuned_tf = norm
            self.speaker.set_tuned_channel(norm)
            print(f"[RADIO-CH] Tuned channel -> {norm or 'CMD NET (no TF internal chatter)'}", flush=True)

    def update_state(self, new_state: dict[str, Any]) -> None:
        with self._state_lock:
            self._state = new_state
        if "tuned_tf" in new_state:
            self.sync_tuned_channel(str(new_state.get("tuned_tf") or ""))

    def is_ue_radio_busy(self) -> bool:
        with self._state_lock:
            return bool(self._state.get("radio_busy", False) or self._state.get("paused", False))

    def on_radio_start(
        self,
        callsign: str,
        caption: str,
        est_dur: float,
        urgent: bool,
        channel: str = "",
        net_tag: str = "CMD",
    ) -> None:
        self.send_udp({
            "action": "radio_caption",
            "callsign": callsign,
            "caption": caption,
            "duration": round(est_dur, 2),
            "urgent": urgent,
            "channel": channel,
            "net": net_tag,
        })

    def _resolve_tf_hq_callsign(self, tf_name: str, state: dict[str, Any]) -> str:
        up = (tf_name or "").strip().upper()
        for tf in state.get("task_forces", []):
            if isinstance(tf, dict) and str(tf.get("callsign", "")).strip().upper() == up:
                for m in tf.get("members", []):
                    if isinstance(m, dict) and str(m.get("role", "")).lower() == "command_hq" and m.get("callsign"):
                        return str(m["callsign"]).strip()
                lead = str(tf.get("lead_unit", "")).strip()
                if lead:
                    return lead
        return "HQ 1"

    def _queue_tf_line(self, line: dict[str, Any], default_channel: str) -> None:
        voice_u = str(line["voice_unit"])
        cap = str(line["caption"])
        urg = bool(line.get("urgent", False))
        prio = int(line.get("priority", 1))
        disp = str(line.get("display_callsign", ""))
        ch = str(line.get("channel", default_channel))
        nt = str(line.get("net_tag", "TF"))
        # Feature flag: in DYNAMIC mode bypass pre-baked WAV bank so EVERY voice line renders live via FasterQwen3TTS!
        pb_intent = "" if self.dynamic_dialogue else str(line.get("prebaked_intent", "")).strip()
        if pb_intent and self.speaker.speak_prebaked(
            voice_u, pb_intent, urgent=urg, display_callsign=disp,
            caption_override=cap, priority=prio, channel=ch, net_tag=nt,
        ):
            return
        self.speaker.speak(
            voice_u, cap, urgent=urg, priority=prio,
            display_callsign=disp, channel=ch, net_tag=nt,
        )

    def _emit_tf_internal_chatter(
        self,
        tf_name: str,
        orders: list[dict[str, Any]],
        state: dict[str, Any],
        *,
        source: str,
        trigger_kind: str = "",
        intent: str = "",
        dec=None,
    ) -> bool:
        """Emit authentic Commander -> Unit order dispatch & Unit -> Commander ack ONLY on the tuned Task Force channel!"""
        tf_up = (tf_name or "").strip().upper()
        if not tf_up or not orders or tf_up != self._tuned_tf:
            return False
        now = time.monotonic()
        # Commander clicks/voice orders ALWAYS relay on the tuned TF net; autonomous OODA relays pace cleanly (>=9s).
        if source == "autonomy" and (now - self._last_tf_chatter_at.get(tf_up, 0.0)) < 9.0:
            return False
        hq_cs = self._resolve_tf_hq_callsign(tf_name, state)
        lines: list[dict[str, Any]] = []
        if self.dynamic_dialogue and dec is not None and getattr(dec, "tf_target", "") and getattr(dec, "tf_dispatch", ""):
            t_cs = str(dec.tf_target).strip()
            urg = bool(getattr(dec, "urgent", False))
            lines.append({
                "voice_unit": hq_cs or "HQ 1",
                "display_callsign": f"{tf_name} -> {t_cs}",
                "caption": str(dec.tf_dispatch).strip(),
                "urgent": urg,
                "channel": tf_name,
                "net_tag": "TF",
                "priority": 1,
            })
            if getattr(dec, "tf_ack", ""):
                lines.append({
                    "voice_unit": t_cs,
                    "display_callsign": f"{t_cs} -> {tf_name}",
                    "caption": str(dec.tf_ack).strip(),
                    "urgent": urg,
                    "channel": tf_name,
                    "net_tag": "TF",
                    "priority": 1,
                })
            self._dyn_dialogue_calls += 1
        if not lines:
            lines = build_tf_order_chatter(tf_name, hq_cs, orders, state, trigger_kind=trigger_kind, intent=intent)
        if not lines:
            return False
        self._last_tf_chatter_at[tf_up] = now
        for line in lines:
            self._queue_tf_line(line, tf_name)
        return True

    def handle_unit_contact_report(self, event: dict[str, Any]) -> None:
        tf_name = str(event.get("task_force", "")).strip()
        if not tf_name or tf_name.upper() != self._tuned_tf:
            return  # Untuned Task Force channel — keep radio clean!
        if self.dynamic_dialogue:
            threading.Thread(target=self._process_dynamic_contact_report, args=(event,), daemon=True).start()
            return
        lines = build_tf_contact_chatter(event)
        if not lines:
            return
        print(
            f"[TF-CONTACT] [{tf_name} NET] spotter={event.get('spotter')} enemy={event.get('enemy_callsign')} "
            f"grid={event.get('enemy_grid')} dist={event.get('dist_m')}m count={event.get('count', 1)}",
            flush=True,
        )
        for line in lines:
            self._queue_tf_line(line, tf_name)

    def _process_dynamic_contact_report(self, event: dict[str, Any]) -> None:
        tf_name = str(event.get("task_force", "")).strip()
        state = self.snapshot_state()
        lines: list[dict[str, Any]]
        llm_ms = 0.0
        # Non-blocking priority guard: never stall a tactical decision; if Qwen3-4B is free, generate live situational call!
        if self._brain_lock.acquire(timeout=1.5):
            try:
                lines, llm_ms = self.brain.craft_dynamic_contact_dialogue(event, state)
                if llm_ms > 0.0:
                    self.record_llm_ms(llm_ms)
                    self._dyn_dialogue_calls += 1
            finally:
                self._brain_lock.release()
        else:
            lines = build_tf_contact_chatter(event)
        if not lines or tf_name.upper() != self._tuned_tf:
            return
        print(
            f"[TF-CONTACT-DYN] [{tf_name} NET] llm={llm_ms:.0f}ms spotter={event.get('spotter')} "
            f"enemy={event.get('enemy_callsign')} grid={event.get('enemy_grid')} | \"{lines[0]['caption']}\"",
            flush=True,
        )
        for line in lines:
            self._queue_tf_line(line, tf_name)

    def handle_unit_field_report(self, event: dict[str, Any]) -> None:
        tf_name = str(event.get("task_force", "")).strip()
        if not tf_name or tf_name.upper() != self._tuned_tf:
            return
        if self.dynamic_dialogue:
            threading.Thread(target=self._process_dynamic_field_report, args=(event,), daemon=True).start()
            return
        line = build_tf_field_report_chatter(event)
        if not line:
            return
        print(
            f"[TF-FIELD] [{tf_name} NET] unit={event.get('unit')} kind={event.get('kind')} | \"{line['caption']}\"",
            flush=True,
        )
        self._queue_tf_line(line, tf_name)

    def _process_dynamic_field_report(self, event: dict[str, Any]) -> None:
        tf_name = str(event.get("task_force", "")).strip()
        state = self.snapshot_state()
        line = None
        llm_ms = 0.0
        if self._brain_lock.acquire(timeout=1.0):
            try:
                line, llm_ms = self.brain.craft_dynamic_field_report(event, state)
                if llm_ms > 0.0:
                    self.record_llm_ms(llm_ms)
                    self._dyn_dialogue_calls += 1
            finally:
                self._brain_lock.release()
        else:
            line = build_tf_field_report_chatter(event)
        if not line or tf_name.upper() != self._tuned_tf:
            return
        print(
            f"[TF-FIELD-DYN] [{tf_name} NET] llm={llm_ms:.0f}ms unit={event.get('unit')} kind={event.get('kind')} | \"{line['caption']}\"",
            flush=True,
        )
        self._queue_tf_line(line, tf_name)

    def handle_transcript_async(self, transcript: str, dur_s: float, stt_ms: float) -> None:
        threading.Thread(
            target=self._process_transcript,
            args=(transcript, dur_s, stt_ms),
            daemon=True,
        ).start()

    def _resolve_voice_persona_unit(self, callsign: str, state: dict[str, Any]) -> str:
        """Resolve a Task Force callsign (e.g. 'DELTA 4') to its lead unit's locked Qwen3 voice ('ALPHA 1')."""
        up = callsign.strip().upper()
        for tf in state.get("task_forces", []):
            if isinstance(tf, dict) and str(tf.get("callsign", "")).strip().upper() == up:
                lead = str(tf.get("lead_unit", "")).strip()
                if lead:
                    return lead
        return callsign

    def _dispatch_brain_orders(
        self,
        dec,
        transcript: str,
        state: dict[str, Any],
        source: str = "commander",
        use_tf_instant_ack: bool = False,
        trigger_kind: str = "",
        order_intent: str = "",
    ) -> None:
        voice_unit = self._resolve_voice_persona_unit(dec.reply_unit, state)
        display_callsign = dec.task_force or dec.reply_unit
        if dec.orders:
            self._last_llm_reply_at = time.monotonic()
            if len(dec.orders) == 1 and not dec.task_force:
                o = dict(dec.orders[0])
                o["transcript"] = transcript
                use_bank = (not self.dynamic_dialogue) and self.speaker.has_prebaked_for_order(
                    str(o.get("callsign", "")), str(o.get("action", "")), str(o.get("feature", "")),
                )
                if use_bank or not dec.radio_reply:
                    o["skip_readback"] = False
                    self.send_udp(o)
                else:
                    o["skip_readback"] = True
                    self.speaker.speak(
                        voice_unit, dec.radio_reply, urgent=dec.urgent, priority=2,
                        display_callsign=display_callsign,
                        on_audio_ready=lambda payload=o: self.send_udp(payload),
                    )
                return

            batch_payload = {
                "action": "batch",
                "source": source,
                "task_force": dec.task_force,
                "mission": dec.mission_summary,
                "transcript": transcript,
                "skip_readback": True,
                "orders": dec.orders,
            }
            # Task Force routine commander orders:
            # - FAST mode: instant (<20 ms) pre-baked CMD NET ack + tuned TF NET relay.
            # - DYNAMIC mode: bypass canned WAVs -> go straight to live bespoke Commander<->Unit TF NET exchange (when tuned) or live CMD NET reply!
            if use_tf_instant_ack and dec.task_force:
                if self.dynamic_dialogue:
                    self.send_udp(batch_payload)
                    if self._emit_tf_internal_chatter(
                        dec.task_force, dec.orders, state, source=source,
                        trigger_kind=trigger_kind, intent=order_intent, dec=dec,
                    ):
                        return
                    if dec.radio_reply:
                        self.speaker.speak(
                            voice_unit, dec.radio_reply, urgent=dec.urgent, priority=2,
                            display_callsign=display_callsign,
                        )
                    return
                tf_intent = pick_task_force_ack_intent(dec.orders, urgent=dec.urgent)
                caption_override = dec.radio_reply or f"{display_callsign}, roger, executing. Out."
                if tf_intent and self.speaker.speak_prebaked(
                    voice_unit, tf_intent, urgent=dec.urgent,
                    display_callsign=display_callsign, caption_override=caption_override,
                ):
                    self.send_udp(batch_payload)
                    self._emit_tf_internal_chatter(
                        dec.task_force, dec.orders, state, source=source,
                        trigger_kind=trigger_kind, intent=order_intent, dec=dec,
                    )
                    return

            if dec.radio_reply:
                if source == "autonomy":
                    # Cortex executes immediately! When tuned into this Task Force's radio channel, speak the actual
                    # Commander -> Unit order dispatch & Unit -> Commander readback on TF NET; otherwise keep CMD NET crisp!
                    self.send_udp(batch_payload)
                    if dec.task_force and self._emit_tf_internal_chatter(
                        dec.task_force, dec.orders, state, source=source,
                        trigger_kind=trigger_kind, intent=order_intent, dec=dec,
                    ):
                        return
                    cortex_key = "" if self.dynamic_dialogue else (pick_cortex_ack_intent(trigger_kind, dec.orders) if dec.task_force else "")
                    if cortex_key and self.speaker.speak_prebaked(
                        voice_unit, cortex_key, urgent=dec.urgent,
                        display_callsign=display_callsign, caption_override=dec.radio_reply, priority=1,
                    ):
                        return
                    self.speaker.speak(
                        voice_unit, dec.radio_reply, urgent=dec.urgent, priority=1,
                        display_callsign=display_callsign,
                    )
                else:
                    self.speaker.speak(
                        voice_unit, dec.radio_reply, urgent=dec.urgent, priority=2,
                        display_callsign=display_callsign,
                        on_audio_ready=lambda payload=batch_payload: self.send_udp(payload),
                    )
                    if dec.task_force:
                        self._emit_tf_internal_chatter(
                            dec.task_force, dec.orders, state, source=source,
                            trigger_kind=trigger_kind, intent=order_intent, dec=dec,
                        )
            else:
                self.send_udp(batch_payload)
                if dec.task_force:
                    self._emit_tf_internal_chatter(
                        dec.task_force, dec.orders, state, source=source,
                        trigger_kind=trigger_kind, intent=order_intent, dec=dec,
                    )
            return

        if dec.radio_reply:
            self.send_udp({
                "action": "status",
                "transcript": f"\"{transcript}\" -> {display_callsign}: {dec.radio_reply}",
            })
            self.speaker.speak(
                voice_unit, dec.radio_reply, urgent=dec.urgent, priority=2 if source == "commander" else 1,
                display_callsign=display_callsign,
            )

    def _process_transcript(self, transcript: str, dur_s: float, stt_ms: float) -> None:
        state = self.snapshot_state()
        det = parse_voice_order(transcript, state=state)
        det_ok = (det.action != "unknown" and not det.error)

        # Task Force creation / disbanding execute deterministically (<1 ms)!
        if det.action in {"form_task_force", "disband_task_force"}:
            payload = det.to_dict()
            print(f"[VOICE-TF] {dur_s:.2f}s stt={stt_ms:.0f}ms | \"{transcript}\" -> {payload}", flush=True)
            self.send_udp(payload)
            return

        # Any tactical command or SitRep addressing an active Task Force routes to Qwen3-4B for AI combined-arms planning!
        addressed_tf = find_addressed_task_force(transcript, state)
        if addressed_tf is not None or self.brain.needs_llm_interpretation(transcript, det_ok):
            with self._brain_lock:
                dec = self.brain.interpret_commander_call(
                    transcript, state, fallback_callsign=det.callsign, addressed_tf=addressed_tf,
                )
            print(
                f"[VOICE+BRAIN] {dur_s:.2f}s stt={stt_ms:.0f}ms llm={dec.latency_ms:.0f}ms "
                f"tf={dec.task_force or '-'} | \"{transcript}\" -> orders={len(dec.orders)} "
                f"reply=({dec.reply_unit}) \"{dec.radio_reply}\"",
                flush=True,
            )
            if dec.orders or dec.radio_reply:
                self._dispatch_brain_orders(
                    dec, transcript, state, source="commander",
                    use_tf_instant_ack=bool(addressed_tf and dec.orders),
                )
                return

        # Fast deterministic path (<1 ms): UE5 validates, executes, and sends back `order_result` for spoken readback!
        payload = det.to_dict()
        print(f"[VOICE] {dur_s:.2f}s stt={stt_ms:.0f}ms | \"{transcript}\" -> {payload}", flush=True)
        self.send_udp(payload)

    def handle_task_force_order_async(self, event: dict[str, Any]) -> None:
        self._tf_click_seq += 1
        seq = self._tf_click_seq
        threading.Thread(target=self._process_task_force_click_order, args=(event, seq), daemon=True).start()

    def _process_task_force_click_order(self, event: dict[str, Any], seq: int) -> None:
        state = self.snapshot_state()
        with self._brain_lock:
            if seq != self._tf_click_seq:
                return  # Superseded by a newer right-click — skip stale request!
            dec = self.brain.interpret_task_force_click_order(event, state, dynamic_dialogue=self.dynamic_dialogue)
            self.record_llm_ms(dec.latency_ms)
        if seq != self._tf_click_seq:
            return
        tf_name = str(event.get("task_force", dec.task_force))
        grid = str(event.get("grid", ""))
        src_tag = "LLM" if dec.used_llm else "FALLBACK"
        osummary = ", ".join(
            f"{o.get('callsign')}:{o.get('action')}@{o.get('grid') or '-'}"
            + (f"[{o.get('doctrine')}]" if o.get("doctrine") else "")
            for o in dec.orders
        )
        print(
            f"[TF-CLICK+BRAIN] tf={tf_name} intent={event.get('intent')} grid={grid} {src_tag} llm={dec.latency_ms:.0f}ms -> "
            f"orders={len(dec.orders)} [{osummary}] mission=\"{dec.mission_summary}\"",
            flush=True,
        )
        if dec.orders or dec.radio_reply:
            self._dispatch_brain_orders(
                dec, f"{tf_name} -> {grid}", state, source="commander",
                use_tf_instant_ack=bool(dec.orders),
                order_intent=str(event.get("intent", "")).lower(),
            )

    def handle_order_result_async(self, event: dict[str, Any]) -> None:
        if event.get("skip_readback") and bool(event.get("ok", True)):
            return  # Multi-unit LLM reply already spoke cleanly (still speak if UE5 refused an order!)
        threading.Thread(target=self._process_order_result, args=(event,), daemon=True).start()

    def _process_order_result(self, event: dict[str, Any]) -> None:
        state = self.snapshot_state()
        # In FAST mode: instant (<20 ms, 0% GPU) locked Qwen3-1.7B pre-baked ack for routine orders!
        if not self.dynamic_dialogue:
            unit, bank_intent, bank_urgent = pick_ack_bank_intent(event, state)
            grid_lbl = str(event.get("grid", "")).strip()
            is_tf_meta = (bank_intent == "tf_formed")
            if bank_intent and self.speaker.speak_prebaked(
                unit, bank_intent, urgent=bank_urgent,
                grid_suffix="" if is_tf_meta else grid_lbl,
                display_callsign=grid_lbl if is_tf_meta else "",
            ):
                return
        # Dynamic / nuanced replies use live Qwen3-4B + FasterQwen3TTS
        with self._brain_lock:
            dec = self.brain.craft_order_readback(event, state, force_dynamic=self.dynamic_dialogue)
            self.record_llm_ms(dec.latency_ms)
            if dec.used_llm and self.dynamic_dialogue:
                self._dyn_dialogue_calls += 1
        if dec.radio_reply:
            self.speaker.speak(dec.reply_unit, dec.radio_reply, urgent=dec.urgent, priority=2)

    def handle_tactical_trigger_async(self, trigger: dict[str, Any]) -> None:
        kind = str(trigger.get("trigger", "")).strip().lower()
        is_mortar_chain = kind in {"tf_mortar_packed", "tf_mortar_arrived_rear"}
        seq = 0
        if not is_mortar_chain:
            self._tf_trigger_seq += 1
            seq = self._tf_trigger_seq
        threading.Thread(target=self._process_tactical_trigger, args=(trigger, seq, is_mortar_chain), daemon=True).start()

    def _process_tactical_trigger(self, trigger: dict[str, Any], seq: int, is_mortar_chain: bool) -> None:
        kind = str(trigger.get("trigger", "")).strip().lower()
        with self._brain_lock:
            if not is_mortar_chain and seq != self._tf_trigger_seq:
                return  # Superseded by a newer trigger while lock was busy — never evaluate stale queued state!
            state = self.snapshot_state()
            if state.get("paused"):
                return
            had_hostiles = bool(state.get("enemies"))
            dec = self.brain.evaluate_tactical_trigger(trigger, state, dynamic_dialogue=self.dynamic_dialogue)
            if dec is not None:
                self.record_llm_ms(dec.latency_ms)
        if dec is None:
            return
        # Post-LLM freshness gate: re-check against LIVE UE5 state in case hostiles died while LLM was thinking!
        live_state = self.snapshot_state()
        if live_state.get("paused"):
            return
        if dec.orders and not is_mortar_chain:
            fresh_orders = validate_orders_against_live_state(
                dec.orders, live_state,
                had_hostiles_at_start=had_hostiles,
                is_battle_eval=(kind == "tf_battle_eval"),
                trigger_kind=kind,
            )
            if len(fresh_orders) < len(dec.orders):
                dropped = len(dec.orders) - len(fresh_orders)
                print(f"[CORTEX-FRESH] trigger={kind} dropped {dropped} stale order(s) (sector changed during {dec.latency_ms:.0f}ms LLM)", flush=True)
            dec.orders = fresh_orders
            if not dec.orders and kind in {"tf_battle_eval", "tf_frontline_needs_support", "tf_support_threatened", "tf_arty_adjust_window", "tf_arty_spotting_complete", "tf_mortar_spotting_complete"}:
                return
        osummary = ", ".join(
            f"{o.get('callsign')}:{o.get('action')}@{o.get('grid') or '-'}"
            + (f"[{o.get('doctrine')}]" if o.get("doctrine") else "")
            for o in dec.orders
        )
        print(
            f"[CORTEX] trigger={kind} unit={trigger.get('unit')} tf={dec.task_force or '-'} "
            f"mode={live_state.get('autonomy_mode','?')} llm={dec.latency_ms:.0f}ms -> "
            f"orders={len(dec.orders)} [{osummary}] reply=\"{dec.radio_reply}\"",
            flush=True,
        )
        self._dispatch_brain_orders(
            dec, f"[CORTEX] {dec.reply_unit}: {dec.radio_reply}", live_state,
            source="autonomy", use_tf_instant_ack=False, trigger_kind=kind,
        )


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
    parser.add_argument("--dynamic-dialogue", action="store_true", help="Feature flag: on-the-fly Qwen3-4B situational dialogue + 100%% live FasterQwen3TTS (toggle live in-game with [F10])")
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
        on_start=lambda c, t, d, u, ch="", nt="CMD": service_holder[0].on_radio_start(c, t, d, u, ch, nt) if service_holder else None,
        is_busy_fn=lambda: service_holder[0].is_ue_radio_busy() if service_holder else False,
        is_llm_busy_fn=lambda: service_holder[0].is_brain_busy() if service_holder else False,
    )
    dyn_boot = bool(args.dynamic_dialogue or os.environ.get("RIVERFRONT_DYNAMIC_DIALOGUE", "").strip().lower() in {"1", "true", "yes", "on"})
    service = VoiceCommanderService(whisper_model, brain, speaker, tx, dynamic_dialogue=dyn_boot)
    service_holder.append(service)
    speaker.start()

    mics = recorder.device_count()
    print(
        f"[VOICE] Online: STT={args.model} | Brain={'Qwen3-4B' if brain.is_llm_online else 'templates'} | "
        f"TTS={args.tts} | Dialogue={'DYNAMIC' if dyn_boot else 'FAST'} | UDP {DAEMON_RX_ADDR[1]}->{UE_RX_ADDR[1]} (mics={mics})",
        flush=True,
    )
    if mics == 0:
        print("[VOICE] WARNING: No Windows recording device detected yet. Plug in a mic — PTT auto-opens on key press.", flush=True)
    print("[VOICE] Hold [~], [Mouse4], or [F6] in ModernCombatRTS to transmit. [F9] Autonomy, [F10] Dynamic Dialogue.", flush=True)

    service.send_udp({
        "action": "status",
        "dynamic_dialogue": dyn_boot,
        "transcript": f"Voice Net & AI Radio Online ({'Dynamic Dialogue' if dyn_boot else 'Fast Mode'})",
    })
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
            elif cmd == "channel_sync":
                service.sync_tuned_channel(str(msg.get("tuned_tf") or ""))
            elif cmd == "dialogue_mode":
                service.set_dynamic_dialogue(bool(msg.get("dynamic", False)), source="ue5_f10")
            elif cmd == "perf_dump":
                print(f"[PERF-SUMMARY] {service.perf_summary()}", flush=True)
            elif cmd == "unit_contact_report":
                if isinstance(msg.get("allies"), list):
                    service.update_state(msg)
                service.handle_unit_contact_report(msg)
            elif cmd == "unit_field_report":
                if isinstance(msg.get("allies"), list):
                    service.update_state(msg)
                service.handle_unit_field_report(msg)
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
            elif cmd == "task_force_order":
                if isinstance(msg.get("allies"), list):
                    service.update_state(msg)
                service.handle_task_force_order_async(msg)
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
                dyn_prompt = build_dynamic_whisper_prompt(service.snapshot_state())
                transcript, ms = transcribe_audio(whisper_model, audio, prompt_text=dyn_prompt)
                if not has_spoken_words(transcript):
                    print(f"[VOICE] Ignored non-speech PTT ({dur_s:.2f}s, stt={ms:.0f}ms, raw={transcript!r})", flush=True)
                    continue
                service.handle_transcript_async(transcript, dur_s, ms)
    except KeyboardInterrupt:
        print("\n[VOICE] Shutting down local voice commander & AI radio.", flush=True)
    finally:
        print(f"[PERF-SUMMARY] {service.perf_summary()}", flush=True)
        recorder.stop()
        speaker.stop()
        brain.stop()
        rx.close()
        tx.close()


if __name__ == "__main__":
    main()

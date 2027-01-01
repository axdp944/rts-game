"""Near-realtime local streaming radio TTS & Windows waveOut playback for ModernCombatRTS.

Uses the approved Engine F (FasterQwen3TTS 1.7B-VoiceDesign in native float16 CUDA Graphs,
~472 ms TTFA, ~0.67 RTF on TITAN RTX) with locked personas and handset DSP from
Tools/RiverfrontAudio/voice_profiles.json, plus an optional low-VRAM Kokoro-82M fallback.

Streams audio chunks directly through a stateful military handset bandpass + AGC + u-law
codec + PTT squelch burst into Windows winmm.dll waveOut (zero extra audio dependencies).
"""

from __future__ import annotations

import ctypes
import json
import queue
import re
import threading
import time
import wave
from dataclasses import dataclass
from pathlib import Path

import numpy as np
from scipy.signal import butter, iirpeak, lfilter, lfilter_zi, resample_poly, sosfilt, sosfilt_zi

TOOLS_DIR = Path(__file__).resolve().parent
ROOT = TOOLS_DIR.parent
PROFILES_PATH = ROOT / "Tools/RiverfrontAudio/voice_profiles.json"

PLAYBACK_RATE = 24_000  # Native Qwen3-TTS & Kokoro sample rate (zero extra upsample overhead!)

DIGIT_WORDS = {
    "0": "zero", "1": "one", "2": "two", "3": "three", "4": "four",
    "5": "five", "6": "six", "7": "seven", "8": "eight", "9": "niner",
}


def format_radio_spoken(text: str) -> str:
    """Enforce military radio pacing (AGENTS.md): comma-paused digits + clean beat before over/out."""
    out = text.strip()
    if not out:
        return out

    # Format grid pairs like "AB 14 12" or "143 128" or "grid 14 12" -> comma-separated spoken digits.
    def _spell_grid_match(m: re.Match[str]) -> str:
        prefix = m.group(1) or ""
        g1 = ", ".join(DIGIT_WORDS[c] for c in m.group(2))
        g2 = ", ".join(DIGIT_WORDS[c] for c in m.group(3))
        lead = "Alpha Bravo, " if prefix.strip().upper() == "AB" else ""
        return f"{lead}{g1}... {g2}"

    out = re.sub(
        r"\b(AB\s+)?(\d{2,3})[\s\-]+(\d{2,3})\b",
        _spell_grid_match,
        out,
        flags=re.IGNORECASE,
    )
    # Single compact 4- or 6-digit grid like "1412" or "143128"
    def _spell_compact_grid(m: re.Match[str]) -> str:
        raw = m.group(1)
        mid = len(raw) // 2
        g1 = ", ".join(DIGIT_WORDS[c] for c in raw[:mid])
        g2 = ", ".join(DIGIT_WORDS[c] for c in raw[mid:])
        return f"{g1}... {g2}"

    out = re.sub(r"\b(\d{4}|\d{6})\b", _spell_compact_grid, out)
    # Callsign numbers like "Alpha 1" -> "Alpha one" (natural single number without weird pause)
    out = re.sub(
        r"\b(HQ|Command|Alpha|Bravo|Charlie|Delta|Echo|Foxtrot|Golf|Hotel|Kilo|Lima|Sierra|Longbow|Rover|Redleg|Mortar|Chalk|Jackal|Viper|Cinder)\s+(\d)\b",
        lambda m: f"{m.group(1)} {('nine' if m.group(2) == '9' else DIGIT_WORDS[m.group(2)])}",
        out,
        flags=re.IGNORECASE,
    )
    # Expand compact metric range abbreviations like "230m" -> "230 meters" for natural TTS speech
    out = re.sub(r"\b(\d{2,4})\s*m\b", r"\1 meters", out)
    # Spell common acronyms cleanly for TTS
    out = re.sub(r"\bDShK\b", "heavy machine gun", out, flags=re.IGNORECASE)
    out = re.sub(r"\bWIA\b", "wounded", out)
    out = re.sub(r"\bKIA\b", "killed in action", out)
    out = re.sub(r"\bHE\b", "H E", out)
    out = re.sub(r"\bRPG\b", "R P G", out)
    out = re.sub(r"\bHMG\b", "heavy machine gun", out)
    out = re.sub(r"\bAT4\b", "A T four", out, flags=re.IGNORECASE)
    out = re.sub(r"\bCAS\b", "close air support", out)
    out = re.sub(r"\bLOS\b", "line of sight", out)
    # Distinct beat pause right before keying out "over" or "out"
    out = re.sub(r"[,\s]+(over|out)[.!?]*$", lambda m: f". {m.group(1).capitalize()}.", out, flags=re.IGNORECASE)
    return out


class StreamingRadioHandset:
    """Stateful real-time military handset radio DSP (24 kHz in -> 24 kHz PCM16 out, zero seam clicks)."""

    def __init__(self, handset: tuple[float, float, float, float, float], seed: int = 1337, rate: int = PLAYBACK_RATE) -> None:
        self.rate = rate
        self.low, self.high, self.presence, self.drive, self.floor = handset
        self.rng = np.random.default_rng(seed)

        nyq = rate * 0.5
        self._bp_sos = butter(4, [max(80.0, self.low) / nyq, min(nyq - 200.0, self.high) / nyq], btype="bandpass", output="sos")
        self._bp_zi = sosfilt_zi(self._bp_sos) * 0.0
        self._pres_sos = butter(2, [max(120.0, self.presence - 400.0) / nyq, min(nyq - 200.0, self.presence + 400.0) / nyq], btype="bandpass", output="sos")
        self._pres_zi = sosfilt_zi(self._pres_sos) * 0.0
        self._post_sos = butter(3, [max(80.0, self.low * 0.85) / nyq, min(nyq - 200.0, self.high) / nyq], btype="bandpass", output="sos")
        self._post_zi = sosfilt_zi(self._post_sos) * 0.0
        self._hiss_sos = butter(2, [1100.0 / nyq, min(nyq - 200.0, self.high + 850.0) / nyq], btype="bandpass", output="sos")
        self._hiss_zi = sosfilt_zi(self._hiss_sos) * 0.0
        self._peak_b, self._peak_a = iirpeak(min(self.rate * 0.42, self.presence), 2.0, fs=self.rate)
        self._peak_zi = lfilter_zi(self._peak_b, self._peak_a) * 0.0
        self._final_sos = butter(4, [max(100.0, self.low * 0.90) / nyq, min(3600.0, self.high) / nyq], btype="bandpass", output="sos")
        self._final_zi = sosfilt_zi(self._final_sos) * 0.0

        self._agc_gain = 1.15
        self._env = 0.08

    def key_in_packet(self) -> np.ndarray:
        """Short ~55 ms authentic PTT carrier click + squelch burst (played immediately while chunk 0 renders!)."""
        n = int(self.rate * 0.058)
        t = np.arange(n, dtype=np.float64) / float(self.rate)
        hiss, self._hiss_zi = sosfilt(self._hiss_sos, self.rng.standard_normal(n), zi=self._hiss_zi)
        sig = hiss * (self.floor + 0.095 * np.exp(-t / 0.014))
        sig += 0.13 * np.cos(2.0 * np.pi * 635.0 * t) * np.exp(-t / 0.0045)
        sig *= np.clip(t / 0.0015, 0.0, 1.0)
        return np.rint(np.clip(sig * 0.85, -0.96, 0.96) * 32767.0).astype("<i2")

    def key_out_packet(self) -> np.ndarray:
        """Short ~90 ms PTT release squelch tail."""
        n = int(self.rate * 0.090)
        t = np.arange(n, dtype=np.float64) / float(self.rate)
        hiss, self._hiss_zi = sosfilt(self._hiss_sos, self.rng.standard_normal(n), zi=self._hiss_zi)
        sig = hiss * (self.floor * 0.5 + 0.115 * np.exp(-t / 0.024))
        sig *= np.clip((0.090 - t) / 0.010, 0.0, 1.0)
        return np.rint(np.clip(sig * 0.82, -0.96, 0.96) * 32767.0).astype("<i2")

    def process_chunk(self, chunk_f32: np.ndarray, src_rate: int = PLAYBACK_RATE) -> np.ndarray:
        dry = np.asarray(chunk_f32, dtype=np.float64)
        if dry.ndim > 1:
            dry = dry.mean(axis=-1)
        if dry.size == 0:
            return np.zeros(0, dtype="<i2")
        if src_rate != self.rate:
            g = int(np.gcd(src_rate, self.rate))
            dry = resample_poly(dry, self.rate // g, src_rate // g)

        # Gentle stateful RMS tracking (avoids per-chunk jump artifacts)
        chunk_rms = float(np.sqrt(np.mean(dry * dry) + 1e-10))
        self._env = 0.72 * self._env + 0.28 * max(chunk_rms, 0.025)
        target_gain = float(np.clip(0.18 / max(self._env, 0.025), 0.75, 3.0))
        gains = np.linspace(self._agc_gain, target_gain, len(dry))
        self._agc_gain = target_gain
        normed = np.clip(dry * gains, -1.2, 1.2)

        voice, self._bp_zi = sosfilt(self._bp_sos, normed, zi=self._bp_zi)
        pres, self._pres_zi = sosfilt(self._pres_sos, voice, zi=self._pres_zi)
        voice = voice + 0.52 * pres
        voice = 0.78 * np.tanh(self.drive * 2.1 * voice)
        voice, self._post_zi = sosfilt(self._post_sos, voice, zi=self._post_zi)

        hiss, self._hiss_zi = sosfilt(self._hiss_sos, self.rng.standard_normal(len(voice)), zi=self._hiss_zi)
        noise_gain = self.floor / (1.0 + 12.0 * min(chunk_rms, 0.3))
        packet = voice + hiss * noise_gain

        # 100% stateful 24 kHz narrowband u-law handset quantization + cone resonance (ZERO stateless resample_poly seam clicks!)
        code = np.sign(packet) * np.log1p(255.0 * np.abs(packet)) / np.log(256.0)
        code = np.rint(np.clip(code, -1.0, 1.0) * 127.0) / 127.0
        sig_q = np.sign(code) * np.expm1(np.abs(code) * np.log(256.0)) / 255.0
        peak_out, self._peak_zi = lfilter(self._peak_b, self._peak_a, sig_q, zi=self._peak_zi)
        cone = 0.78 * sig_q + 0.45 * peak_out
        out, self._final_zi = sosfilt(self._final_sos, cone, zi=self._final_zi)
        out = np.tanh(out * 1.55) * 0.88
        return np.rint(np.clip(out, -0.96, 0.96) * 32767.0).astype("<i2")


class WinMMStreamPlayer:
    """Zero-dependency streaming PCM16 audio output via Windows winmm.dll waveOut."""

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

    def __init__(self, sample_rate: int = PLAYBACK_RATE) -> None:
        self.rate = sample_rate
        self._winmm = ctypes.windll.winmm
        self._hwo = ctypes.c_void_p()
        self._inflight: list[tuple[ctypes.Array, WinMMStreamPlayer.WAVEHDR]] = []
        self._open = False
        self._lock = threading.Lock()

    def open(self) -> bool:
        with self._lock:
            if self._open:
                return True
            wfx = self.WAVEFORMATEX(self.WAVE_FORMAT_PCM, 1, self.rate, self.rate * 2, 2, 16, 0)
            rc = self._winmm.waveOutOpen(ctypes.byref(self._hwo), self.WAVE_MAPPER, ctypes.byref(wfx), 0, 0, 0)
            self._open = (rc == 0)
            return self._open

    def _reap_done_locked(self) -> None:
        still = []
        for buf, hdr in self._inflight:
            if hdr.dwFlags & self.WHDR_DONE:
                self._winmm.waveOutUnprepareHeader(self._hwo, ctypes.byref(hdr), ctypes.sizeof(hdr))
            else:
                still.append((buf, hdr))
        self._inflight = still

    def write(self, pcm16: np.ndarray) -> None:
        if pcm16.size == 0:
            return
        if not self.open():
            return
        raw = pcm16.astype("<i2", copy=False).tobytes()
        with self._lock:
            self._reap_done_locked()
            buf = ctypes.create_string_buffer(raw, len(raw))
            hdr = self.WAVEHDR()
            hdr.lpData = ctypes.cast(buf, ctypes.c_char_p)
            hdr.dwBufferLength = len(raw)
            self._winmm.waveOutPrepareHeader(self._hwo, ctypes.byref(hdr), ctypes.sizeof(hdr))
            self._winmm.waveOutWrite(self._hwo, ctypes.byref(hdr), ctypes.sizeof(hdr))
            self._inflight.append((buf, hdr))

    def drain(self, timeout_s: float = 20.0) -> None:
        deadline = time.perf_counter() + timeout_s
        while time.perf_counter() < deadline:
            with self._lock:
                self._reap_done_locked()
                if not self._inflight:
                    return
            time.sleep(0.02)

    def stop_immediately(self) -> None:
        with self._lock:
            if not self._open:
                return
            self._winmm.waveOutReset(self._hwo)
            self._reap_done_locked()

    def close(self) -> None:
        self.stop_immediately()
        with self._lock:
            if self._open:
                self._winmm.waveOutClose(self._hwo)
                self._open = False


@dataclass(frozen=True, slots=True)
class RadioPersona:
    callsign_key: str
    calm_instruct: str
    urgent_instruct: str
    handset: tuple[float, float, float, float, float]
    kokoro_voice: str
    seed: int


ACK_BANK_DIR = ROOT / "Intermediate/RiverfrontVoiceAckBank"


@dataclass(slots=True)
class RadioSpeechJob:
    callsign: str
    caption: str
    urgent: bool = False
    priority: int = 1  # 2 = direct commander reply (preempts lower priority), 1 = proactive sitrep / TF net chatter
    prebaked_pcm: np.ndarray | None = None  # When set: instant <20 ms locked Qwen3-1.7B playback (0% GPU!)
    on_audio_ready: Any = None  # Optional zero-arg callback fired right when radio playback starts (keeps unit movement in sync!)
    display_callsign: str = ""  # Optional HUD callsign override (e.g. 'DELTA 1 -> ALPHA 1')
    channel: str = ""  # Empty = CMD NET (always audible); non-empty = Task Force channel (e.g. 'DELTA 1')
    net_tag: str = "CMD"  # 'CMD' or 'TF'


class RealtimeRadioSpeaker:
    """Background worker that plays instant pre-baked locked Qwen3-1.7B acks (<20 ms, 0% GPU)
    and streams live FasterQwen3TTS 1.7B-VoiceDesign (or Kokoro) for dynamic SitReps, Cortex, and tuned TF Net chatter."""

    def __init__(self, backend: str = "qwen3", chunk_size: int = 10, on_start=None, is_busy_fn=None, is_llm_busy_fn=None) -> None:
        self.backend = backend.lower()
        self.chunk_size = chunk_size
        self._on_start = on_start
        self._is_busy_fn = is_busy_fn
        self._is_llm_busy_fn = is_llm_busy_fn
        self._personas = self._load_locked_personas()
        self._ack_bank: dict[tuple[str, str], list[tuple[str, np.ndarray]]] = {}
        self._ack_cursor: dict[tuple[str, str], int] = {}
        self._load_ack_bank()
        self._model = None
        self._player = WinMMStreamPlayer(PLAYBACK_RATE)
        self._queue: queue.Queue[RadioSpeechJob | None] = queue.Queue()
        self._stop_evt = threading.Event()
        self._thread: threading.Thread | None = None
        self._loaded = False
        self._recent_captions: dict[str, float] = {}
        self._ewma_rtf: float = 0.88  # Rolling live RTF under UE5 GPU load for exact underrun-free pre-buffering
        self._channel_lock = threading.Lock()
        self._tuned_channel: str = ""
        self._active_tf_channel: str = ""
        self._cancel_tf_evt = threading.Event()
        self.stats_live_clips: int = 0
        self.stats_bank_clips: int = 0
        self.stats_dropped_tf: int = 0
        self.stats_ttfa_ms: list[float] = []
        self.stats_rtf: list[float] = []

    def stats_summary(self) -> str:
        avg_ttfa = (sum(self.stats_ttfa_ms) / len(self.stats_ttfa_ms)) if self.stats_ttfa_ms else 0.0
        max_ttfa = max(self.stats_ttfa_ms) if self.stats_ttfa_ms else 0.0
        avg_rtf = (sum(self.stats_rtf) / len(self.stats_rtf)) if self.stats_rtf else 0.0
        return (
            f"live={self.stats_live_clips} bank={self.stats_bank_clips} dropped_tf={self.stats_dropped_tf} "
            f"avg_ttfa={avg_ttfa:.0f}ms max_ttfa={max_ttfa:.0f}ms avg_rtf={avg_rtf:.2f}"
        )

    def set_tuned_channel(self, channel: str) -> None:
        """Switch active Task Force radio channel; flushes queued/active internal chatter from previous channel."""
        norm = (channel or "").strip().upper()
        with self._channel_lock:
            if norm == self._tuned_channel:
                return
            self._tuned_channel = norm
            active_old = self._active_tf_channel
            if active_old and active_old != norm:
                self._cancel_tf_evt.set()
                self._player.stop_immediately()
        # Drain queued TF-net jobs belonging to other channels while keeping CMD-net jobs intact
        kept: list[RadioSpeechJob] = []
        while True:
            try:
                item = self._queue.get_nowait()
                if item is None:
                    continue
                if item.net_tag != "TF" or item.channel.upper() == norm:
                    kept.append(item)
            except queue.Empty:
                break
        for item in kept:
            self._queue.put(item)

    def get_tuned_channel(self) -> str:
        with self._channel_lock:
            return self._tuned_channel

    def _load_ack_bank(self) -> None:
        manifest_path = ACK_BANK_DIR / "manifest.json"
        if not manifest_path.is_file():
            return
        try:
            manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        except Exception:
            return
        loaded = 0
        for item in manifest.get("clips", []):
            wav_path = ACK_BANK_DIR / str(item.get("file", ""))
            if not wav_path.is_file():
                continue
            try:
                with wave.open(str(wav_path), "rb") as wf:
                    if wf.getnchannels() != 1 or wf.getsampwidth() != 2 or wf.getframerate() != PLAYBACK_RATE:
                        continue
                    pcm = np.frombuffer(wf.readframes(wf.getnframes()), dtype="<i2").copy()
                key = (str(item["squad"]).upper(), str(item["intent"]).lower())
                self._ack_bank.setdefault(key, []).append((str(item.get("caption", "")), pcm))
                loaded += 1
            except Exception:
                continue
        if loaded > 0:
            print(f"[TTS] Loaded {loaded} instant pre-baked locked Qwen3-1.7B ack clips into RAM (<20ms playback, 0% GPU).", flush=True)

    def _resolve_bank_squad(self, callsign: str) -> str:
        up = callsign.strip().upper()
        for key, bank_key in (
            ("STEEL RAIN", "STEEL_RAIN"),
            ("REDLEG", "REDLEG"), ("MORTAR", "REDLEG"),
            ("HQ", "BRAVO"), ("COMMAND", "BRAVO"),
            ("ALPHA 2", "CHARLIE"), ("ALPHA 3", "CHARLIE"),
            ("ALPHA", "ALPHA"), ("BRAVO", "BRAVO"), ("CHARLIE", "CHARLIE"),
            ("LONGBOW", "LONGBOW"), ("SNIPER", "LONGBOW"),
            ("ROVER", "ROVER"), ("JACKAL", "ROVER"), ("CHALK", "ROVER"),
        ):
            if key in up:
                return bank_key
        return "ALPHA"

    def has_prebaked_for_order(self, callsign: str, action: str, feature: str = "") -> bool:
        """True if this routine single-unit order has an instant (<20 ms) locked Qwen3-1.7B clip in RAM."""
        if self.backend == "off" or not self._ack_bank:
            return False
        act = (action or "").strip().lower()
        feat = (feature or "").strip().lower()
        intent_map = {
            "assault": "assault", "suppress": "suppress", "smoke": "smoke",
            "bound": "bound", "take_and_hold": "take_and_hold", "withdraw": "withdraw",
            "stealth_move": "stealth", "halt": "hold", "hold_position": "hold",
            "posture": "posture", "mortar_deploy": "mortar_deploy", "mortar_undeploy": "mortar_undeploy",
            "artillery_adjust": "artillery_adjust", "artillery_cancel": "artillery_cancel",
            "move": f"move_{feat}" if feat in ("treeline", "house", "wall", "high_ground") else "move_calm",
        }
        intent_key = intent_map.get(act, "")
        if not intent_key:
            return False
        sq = self._resolve_bank_squad(callsign)
        if (sq, intent_key) in self._ack_bank:
            return True
        return intent_key.startswith("move_") and (sq, "move_calm") in self._ack_bank

    def speak_prebaked(
        self,
        callsign: str,
        intent_key: str,
        urgent: bool = False,
        grid_suffix: str = "",
        display_callsign: str = "",
        caption_override: str = "",
        priority: int = 2,
        channel: str = "",
        net_tag: str = "CMD",
    ) -> bool:
        """Queue an instant (<20 ms, 0% GPU) pre-baked locked Qwen3-1.7B radio ack; returns False if not in bank."""
        if self.backend == "off" or not intent_key or not self._ack_bank:
            return False
        sq = self._resolve_bank_squad(callsign)
        key = (sq, intent_key.lower())
        takes = self._ack_bank.get(key)
        if not takes and intent_key.startswith("move_"):
            takes = self._ack_bank.get((sq, "move_calm"))
        if not takes:
            return False
        idx = self._ack_cursor.get(key, 0) % len(takes)
        self._ack_cursor[key] = idx + 1
        caption, pcm = takes[idx]
        if caption_override:
            caption = caption_override
        elif grid_suffix:
            caption = f"{caption} [{grid_suffix}]"
        self._enqueue_job(RadioSpeechJob(
            callsign=callsign, caption=caption, urgent=urgent, priority=priority,
            prebaked_pcm=pcm, display_callsign=display_callsign,
            channel=channel, net_tag=net_tag,
        ))
        return True

    def _enqueue_job(self, job: RadioSpeechJob) -> None:
        # Strict Task Force radio channel gate: never queue internal TF chatter for an untuned channel!
        if job.net_tag == "TF":
            tuned = self.get_tuned_channel()
            if not tuned or job.channel.strip().upper() != tuned:
                return

        now = time.monotonic()
        cap_key = f"{job.net_tag}:{job.channel}:{job.display_callsign or job.callsign}:{job.caption.strip().lower()}"
        if job.priority <= 1 and (now - self._recent_captions.get(cap_key, -999.0)) < 25.0:
            return  # Drop duplicate Cortex / repeating 2-line TF chatter cleanly!
        self._recent_captions[cap_key] = now
        if len(self._recent_captions) > 32:
            self._recent_captions = {k: t for k, t in self._recent_captions.items() if (now - t) < 30.0}

        kept_cmd: list[RadioSpeechJob] = []
        kept_tf: list[RadioSpeechJob] = []
        while True:
            try:
                item = self._queue.get_nowait()
                if item is None:
                    continue
                if item.priority >= 2:
                    kept_cmd.append(item)
                elif item.net_tag == "TF" and job.net_tag == "TF":
                    kept_tf.append(item)  # Keep 1 prior TF job so 2-way Commander->Unit + Unit->Commander plays in order!
                elif job.priority < 2 and item.net_tag != "TF":
                    kept_cmd.append(item)
            except queue.Empty:
                break
        if job.priority >= 2:
            # Player PTT / direct commander call preempts old low-priority chatter cleanly
            self.stats_dropped_tf += len(kept_tf)
            for item in kept_cmd[-1:]:
                self._queue.put(item)
        else:
            for item in kept_cmd[-1:]:
                self._queue.put(item)
            if len(kept_tf) > 2:
                self.stats_dropped_tf += len(kept_tf) - 2
            for item in kept_tf[-2:]:
                self._queue.put(item)
        self._queue.put(job)

    def _load_locked_personas(self) -> dict[str, RadioPersona]:
        data = json.loads(PROFILES_PATH.read_text(encoding="utf-8"))
        units = data["units"]
        cff = units["us_mortar_cff_radio"]
        squad = units["us_infantry_squad_chatter"]["voices"]
        spotter = units["us_sniper_spotter_qwen"]["voices"]["VOICE_SPOTTER"]
        hs_obs = tuple(float(x) for x in cff["handsets_dsp"]["observer"])
        hs_fdc = tuple(float(x) for x in cff["handsets_dsp"]["fdc"])
        o1 = cff["voices"]["O1_Gravelly_Veteran_JTAC"]["instruct"]
        o4 = cff["voices"]["O4_Deep_Senior_NCO"]["instruct"]
        o5 = cff["voices"]["O5_Southern_JTAC"]["instruct"]
        f6 = cff["voices"]["F6_Deep_Command_FDC"]["instruct"]

        # Distinct per-squad handset EQ tweaks derived from locked profiles so squads are immediately recognizable
        hs_bravo = tuple(float(x) for x in units["us_mortar_radio"]["handsets_dsp"]["Bravo"])
        hs_charlie = tuple(float(x) for x in units["us_mortar_radio"]["handsets_dsp"]["Charlie"])

        return {
            # Task Force Commander HQ uses locked O4_Deep_Senior_NCO so HQ is unmistakably distinct from ALPHA 1 (O1)!
            "HQ": RadioPersona("HQ", o4, o4, hs_obs, "am_onyx", 8104),
            "COMMAND": RadioPersona("COMMAND", o4, o4, hs_obs, "am_onyx", 8104),
            "ALPHA 2": RadioPersona("ALPHA 2", o5, squad["VOICE_BRAVO"], hs_bravo, "am_michael", 8105),
            "ALPHA 3": RadioPersona("ALPHA 3", o4, squad["VOICE_CHARLIE"], hs_charlie, "am_fenrir", 8106),
            "ALPHA": RadioPersona("ALPHA", o1, squad["VOICE_ALPHA"], hs_obs, "am_fenrir", 8101),
            "BRAVO": RadioPersona("BRAVO", o4, squad["VOICE_BRAVO"], hs_bravo, "am_michael", 8104),
            "CHARLIE": RadioPersona("CHARLIE", o5, squad["VOICE_CHARLIE"], hs_charlie, "am_fenrir", 8105),
            "LONGBOW": RadioPersona("LONGBOW", spotter, spotter, hs_obs, "am_michael", 8301),
            "SNIPER": RadioPersona("SNIPER", spotter, spotter, hs_obs, "am_michael", 8301),
            "REDLEG": RadioPersona("REDLEG", f6, f6, hs_fdc, "am_onyx", 8207),
            "MORTAR": RadioPersona("MORTAR", f6, f6, hs_fdc, "am_onyx", 8207),
            "STEEL RAIN": RadioPersona("STEEL RAIN", f6, f6, hs_fdc, "am_onyx", 8206),
            "ROVER": RadioPersona("ROVER", o4, o4, hs_fdc, "am_onyx", 8401),
            "JACKAL": RadioPersona("JACKAL", o5, o5, hs_obs, "am_fenrir", 8402),
            "CHALK": RadioPersona("CHALK", o4, o4, hs_fdc, "am_michael", 8403),
            "DEFAULT": RadioPersona("DEFAULT", o1, squad["VOICE_ALPHA"], hs_obs, "am_fenrir", 8101),
        }

    def resolve_persona(self, callsign: str) -> RadioPersona:
        up = callsign.strip().upper()
        for key in ("STEEL RAIN", "REDLEG", "MORTAR", "HQ", "COMMAND", "ALPHA 2", "ALPHA 3", "ALPHA", "BRAVO", "CHARLIE", "LONGBOW", "SNIPER", "ROVER", "JACKAL", "CHALK"):
            if key in up:
                return self._personas[key]
        return self._personas["DEFAULT"]

    def load(self) -> None:
        if self._loaded or self.backend == "off":
            return
        import torch

        t0 = time.perf_counter()
        if self.backend == "qwen3":
            from faster_qwen3_tts import FasterQwen3TTS

            model_id = "Qwen/Qwen3-TTS-12Hz-1.7B-VoiceDesign"
            print(f"[TTS] Loading FasterQwen3TTS ({model_id}, float16 CUDA-Graph)...", flush=True)
            self._model = FasterQwen3TTS.from_pretrained(
                model_id, device="cuda", dtype=torch.float16, attn_implementation="sdpa"
            )
            # Capture CUDA graphs once at startup so first live radio call hits ~470 ms TTFA!
            tw = time.perf_counter()
            p = self._personas["ALPHA"]
            _ = list(self._model.generate_voice_design_streaming(
                text="Solid copy. Out.", instruct=p.calm_instruct, language="English", chunk_size=self.chunk_size,
            ))
            torch.cuda.synchronize()
            print(
                f"[TTS] FasterQwen3TTS ready in {time.perf_counter() - t0:.2f}s "
                f"(CUDA graphs captured in {time.perf_counter() - tw:.1f}s).",
                flush=True,
            )
        elif self.backend == "kokoro":
            from kokoro import KPipeline

            dev = "cuda" if torch.cuda.is_available() else "cpu"
            print(f"[TTS] Loading Kokoro-82M on {dev}...", flush=True)
            self._model = KPipeline(lang_code="a", device=dev, repo_id="hexgrad/Kokoro-82M")
            for v in ("am_fenrir", "am_michael", "am_onyx"):
                _ = list(self._model("Copy. Out.", voice=v, speed=1.02))
            print(f"[TTS] Kokoro-82M ready in {time.perf_counter() - t0:.2f}s.", flush=True)
        else:
            raise ValueError(f"Unsupported TTS backend: {self.backend}")
        self._loaded = True

    def start(self) -> None:
        if self.backend == "off":
            return
        self.load()
        self._stop_evt.clear()
        self._thread = threading.Thread(target=self._worker_loop, daemon=True)
        self._thread.start()

    def stop(self) -> None:
        self._stop_evt.set()
        self._queue.put(None)
        if self._thread:
            self._thread.join(timeout=3.0)
            self._thread = None
        self._player.close()

    def speak(
        self,
        callsign: str,
        caption: str,
        urgent: bool = False,
        priority: int = 1,
        on_audio_ready=None,
        display_callsign: str = "",
        channel: str = "",
        net_tag: str = "CMD",
    ) -> None:
        if self.backend == "off" or not caption.strip():
            if on_audio_ready is not None:
                try:
                    on_audio_ready()
                except Exception:
                    pass
            return
        self._enqueue_job(RadioSpeechJob(
            callsign=callsign, caption=caption, urgent=urgent, priority=priority,
            on_audio_ready=on_audio_ready, display_callsign=display_callsign,
            channel=channel, net_tag=net_tag,
        ))

    def synthesize_to_pcm(self, callsign: str, caption: str, urgent: bool = False) -> tuple[np.ndarray, float, float]:
        """Synchronous helper for testing/benchmarking; returns (pcm16_24k, ttfa_ms, total_ms)."""
        if not self._loaded:
            self.load()
        persona = self.resolve_persona(callsign)
        spoken = format_radio_spoken(caption)
        dsp = StreamingRadioHandset(persona.handset, seed=persona.seed + (hash(caption) & 0xFFFF))
        parts = [dsp.key_in_packet()]
        t0 = time.perf_counter()
        ttfa_ms = 0.0
        for chunk, sr in self._iter_raw_chunks(persona, spoken, urgent):
            if ttfa_ms <= 0.0:
                ttfa_ms = (time.perf_counter() - t0) * 1000.0
            parts.append(dsp.process_chunk(chunk, sr))
        total_ms = (time.perf_counter() - t0) * 1000.0
        parts.append(dsp.key_out_packet())
        return np.concatenate(parts), ttfa_ms, total_ms

    def _iter_raw_chunks(self, persona: RadioPersona, spoken: str, urgent: bool):
        import torch

        if self.backend == "qwen3":
            instruct = persona.urgent_instruct if urgent else persona.calm_instruct
            torch.manual_seed(persona.seed + (abs(hash(spoken)) % 5000))
            for chunk, sr, _meta in self._model.generate_voice_design_streaming(
                text=spoken, instruct=instruct, language="English", chunk_size=self.chunk_size,
            ):
                yield np.asarray(chunk, dtype=np.float32), int(sr)
        elif self.backend == "kokoro":
            for _gs, _ps, audio in self._model(spoken, voice=persona.kokoro_voice, speed=1.02):
                arr = audio.detach().cpu().numpy() if isinstance(audio, torch.Tensor) else np.asarray(audio, dtype=np.float32)
                yield arr, 24_000

    def _worker_loop(self) -> None:
        while not self._stop_evt.is_set():
            job = self._queue.get()
            if job is None or self._stop_evt.is_set():
                break
            # Re-verify TF radio channel right before synthesis in case player clicked another TF while queued!
            if job.net_tag == "TF":
                tuned = self.get_tuned_channel()
                if not tuned or job.channel.strip().upper() != tuned:
                    continue
            # Yield cleanly while UE5 Mortar CFF or Apache radio is actively speaking (up to 4s)
            wait_until = time.perf_counter() + 4.0
            while self._is_busy_fn and self._is_busy_fn() and time.perf_counter() < wait_until and not self._stop_evt.is_set():
                time.sleep(0.12)
            # Yield live GPU TTS for internal TF chatter while Qwen3-4B is actively running so LLM latency stays fast!
            if job.net_tag == "TF" and job.prebaked_pcm is None and self._is_llm_busy_fn:
                llm_wait_until = time.perf_counter() + 3.5
                while self._is_llm_busy_fn() and time.perf_counter() < llm_wait_until and not self._stop_evt.is_set():
                    time.sleep(0.08)
                tuned = self.get_tuned_channel()
                if not tuned or job.channel.strip().upper() != tuned:
                    continue
            if self._stop_evt.is_set():
                break
            with self._channel_lock:
                self._active_tf_channel = job.channel.strip().upper() if job.net_tag == "TF" else ""
                self._cancel_tf_evt.clear()
            try:
                self._stream_job(job)
            finally:
                with self._channel_lock:
                    self._active_tf_channel = ""

    def _emit_on_start(self, hud_callsign: str, caption: str, est_dur: float, urgent: bool, channel: str, net_tag: str) -> None:
        if not self._on_start:
            return
        try:
            self._on_start(hud_callsign, caption, est_dur, urgent, channel, net_tag)
        except TypeError:
            self._on_start(hud_callsign, caption, est_dur, urgent)

    def _stream_job(self, job: RadioSpeechJob) -> None:
        ready_fired = False

        def fire_ready() -> None:
            nonlocal ready_fired
            if not ready_fired and job.on_audio_ready is not None:
                ready_fired = True
                try:
                    job.on_audio_ready()
                except Exception as exc:
                    print(f"[RADIO-TX] on_audio_ready err: {exc}", flush=True)

        hud_callsign = job.display_callsign or job.callsign
        if job.prebaked_pcm is not None:
            t0 = time.perf_counter()
            dur_s = job.prebaked_pcm.size / float(PLAYBACK_RATE)
            fire_ready()
            self._emit_on_start(hud_callsign, job.caption, max(2.8, dur_s + 0.6), job.urgent, job.channel, job.net_tag)
            self._player.write(job.prebaked_pcm)
            ttfa_ms = (time.perf_counter() - t0) * 1000.0
            self.stats_bank_clips += 1
            self._player.drain(timeout_s=12.0)
            net_lbl = f"{job.channel} NET" if job.channel else job.net_tag
            print(
                f"[RADIO-TX] [{net_lbl}] {hud_callsign} (INSTANT-BANK voice={job.callsign}) TTFA={ttfa_ms:.0f}ms dur={dur_s:.2f}s | \"{job.caption}\"",
                flush=True,
            )
            return

        persona = self.resolve_persona(job.callsign)
        spoken = format_radio_spoken(job.caption)
        dsp = StreamingRadioHandset(persona.handset, seed=persona.seed + (abs(hash(job.caption)) % 9000))

        t0 = time.perf_counter()
        ttfa_ms = 0.0
        total_samples = 0
        playback_started = False
        buffered_pcm: list[np.ndarray] = []
        buffered_samples = 0
        mode_tag = "STREAM"
        # Estimate total spoken duration so we pre-buffer ONLY the exact lead time needed to never starve waveOut!
        est_total_dur_s = max(2.2, min(9.5, len(spoken.split()) * 0.38 + 0.8))

        def flush_start() -> None:
            nonlocal playback_started, ttfa_ms
            if playback_started:
                return
            ttfa_ms = (time.perf_counter() - t0) * 1000.0
            fire_ready()
            est_dur = max(3.0, min(10.0, est_total_dur_s + 0.8))
            self._emit_on_start(hud_callsign, job.caption, est_dur, job.urgent, job.channel, job.net_tag)
            # Combine key-in chirp + pre-buffered chunks into ONE contiguous waveOut buffer (zero initial gap!)
            head = np.concatenate([dsp.key_in_packet(), *buffered_pcm])
            buffered_pcm.clear()
            self._player.write(head)
            playback_started = True

        try:
            for raw_chunk, sr in self._iter_raw_chunks(persona, spoken, job.urgent):
                if self._stop_evt.is_set() or (job.net_tag == "TF" and self._cancel_tf_evt.is_set()):
                    break
                pcm = dsp.process_chunk(raw_chunk, sr)
                if pcm.size == 0:
                    continue
                total_samples += pcm.size
                elapsed_s = max(0.001, time.perf_counter() - t0)
                audio_so_far_s = total_samples / float(PLAYBACK_RATE)
                live_rtf = elapsed_s / max(0.15, audio_so_far_s)
                if audio_so_far_s >= 0.70:
                    self._ewma_rtf = 0.55 * self._ewma_rtf + 0.45 * live_rtf

                if playback_started:
                    self._player.write(pcm)
                else:
                    buffered_pcm.append(pcm)
                    buffered_samples += pcm.size
                    buf_s = buffered_samples / float(PLAYBACK_RATE)
                    eff_rtf = max(self._ewma_rtf, live_rtf if audio_so_far_s >= 0.70 else self._ewma_rtf)
                    deficit_s = est_total_dur_s * max(0.0, eff_rtf - 0.88)
                    needed_buf_s = max(0.75, deficit_s + 0.55)
                    if buf_s >= needed_buf_s:
                        flush_start()

            if total_samples > 0 and not (job.net_tag == "TF" and self._cancel_tf_evt.is_set()):
                if not playback_started:
                    mode_tag = "SHORT-BUF"
                    flush_start()
                self._player.write(dsp.key_out_packet())
                self._player.drain(timeout_s=18.0)
                total_ms = (time.perf_counter() - t0) * 1000.0
                dur_s = total_samples / float(PLAYBACK_RATE)
                final_rtf = (total_ms / 1000.0) / max(0.1, dur_s)
                self._ewma_rtf = 0.50 * self._ewma_rtf + 0.50 * final_rtf
                self.stats_live_clips += 1
                self.stats_ttfa_ms.append(ttfa_ms)
                self.stats_rtf.append(final_rtf)
                net_lbl = f"{job.channel} NET" if job.channel else job.net_tag
                print(
                    f"[RADIO-TX] [{net_lbl}] {hud_callsign} ({'URGENT' if job.urgent else 'CALM'} {mode_tag} voice={job.callsign}) "
                    f"TTFA={ttfa_ms:.0f}ms total={total_ms:.0f}ms dur={dur_s:.2f}s RTF={final_rtf:.2f} | \"{job.caption}\"",
                    flush=True,
                )
        except Exception as exc:
            print(f"[RADIO-TX] ERR {job.callsign}: {exc}", flush=True)
        finally:
            fire_ready()

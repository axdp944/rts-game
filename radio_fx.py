#!/usr/bin/env python3
"""Analyze radio references, prepare dry speech, and render tactical radio audio."""

from __future__ import annotations

import argparse
import importlib.util
import json
import math
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Any

import librosa
import numpy as np
import soundfile as sf
from scipy import signal
from scipy.signal import find_peaks, resample_poly


PROFILE_DEFAULTS = {
    "analysis_sample_rate_hz": 16000,
    "radio_band_hz": {"low": 300, "high": 3000},
    "noise_floor_dbfs": -60.0,
    "speech_threshold_dbfs": -42.0,
}


def read_audio(path: Path) -> tuple[np.ndarray, int]:
    """Read soundfile-compatible audio, falling back to pydub/ffmpeg for MP3."""
    try:
        audio, rate = sf.read(str(path), dtype="float32", always_2d=True)
        return audio.mean(axis=1), int(rate)
    except (RuntimeError, sf.LibsndfileError) as exc:
        try:
            from pydub import AudioSegment
        except ImportError as pydub_exc:
            raise RuntimeError(
                f"Could not decode {path}. Install pydub and FFmpeg, then ensure ffmpeg is on PATH."
            ) from pydub_exc
        try:
            segment = AudioSegment.from_file(str(path)).set_sample_width(2)
        except Exception as decode_exc:
            raise RuntimeError(
                f"Audio decoder could not read {path}. Check the file and FFmpeg installation."
            ) from decode_exc
        samples = np.asarray(segment.get_array_of_samples(), dtype=np.float32)
        channels = max(1, segment.channels)
        samples = samples.reshape(-1, channels).mean(axis=1) / 32768.0
        return samples, int(segment.frame_rate)


def write_audio(path: Path, audio: np.ndarray, rate: int) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    clean = np.nan_to_num(np.asarray(audio, dtype=np.float32), nan=0.0, posinf=0.0, neginf=0.0)
    sf.write(str(path), np.clip(clean, -1.0, 1.0), rate, subtype="PCM_16")


def resample(audio: np.ndarray, old_rate: int, new_rate: int) -> np.ndarray:
    if old_rate == new_rate:
        return np.asarray(audio, dtype=np.float32)
    divisor = math.gcd(int(old_rate), int(new_rate))
    return resample_poly(audio, new_rate // divisor, old_rate // divisor).astype(np.float32)


def frame_rms(audio: np.ndarray, rate: int, frame_ms: float = 20.0, hop_ms: float = 10.0) -> tuple[np.ndarray, int]:
    frame = max(1, round(rate * frame_ms / 1000))
    hop = max(1, round(rate * hop_ms / 1000))
    if len(audio) < frame:
        padded = np.pad(audio, (0, frame - len(audio)))
        return np.asarray([np.sqrt(np.mean(padded * padded) + 1e-15)]), hop
    count = 1 + (len(audio) - frame) // hop
    windows = np.lib.stride_tricks.sliding_window_view(audio, frame)[::hop][:count]
    return np.sqrt(np.mean(windows * windows, axis=1) + 1e-15), hop


def dbfs(value: float) -> float:
    return float(20.0 * np.log10(max(float(value), 1e-12)))


def spans_from_mask(mask: np.ndarray, hop: int, rate: int, min_seconds: float = 0.0) -> list[tuple[int, int]]:
    if not len(mask):
        return []
    changes = np.diff(np.r_[False, mask, False].astype(np.int8))
    starts = np.flatnonzero(changes == 1)
    ends = np.flatnonzero(changes == -1)
    min_frames = max(1, math.ceil(min_seconds * rate / hop))
    return [(int(a * hop), int(min(len(mask), b) * hop)) for a, b in zip(starts, ends) if b - a >= min_frames]


def merge_spans(spans: list[tuple[int, int]], max_gap: int) -> list[tuple[int, int]]:
    if not spans:
        return []
    merged = [list(spans[0])]
    for start, end in spans[1:]:
        if start - merged[-1][1] <= max_gap:
            merged[-1][1] = end
        else:
            merged.append([start, end])
    return [(int(a), int(b)) for a, b in merged]


def spectral_metrics(audio: np.ndarray, rate: int) -> dict[str, Any]:
    if len(audio) < 32:
        return {"effective_band_hz": {"low_5pct_energy": None, "high_95pct_energy": None}, "spectral_rolloff_hz": {"85pct": None, "95pct": None}}
    sample = audio[: min(len(audio), rate * 45)]
    freqs, power = signal.welch(sample, fs=rate, nperseg=min(8192, max(256, 2 ** int(math.floor(math.log2(len(sample)))))))
    power = np.maximum(power, 0)
    use = freqs >= 40
    freqs, power = freqs[use], power[use]
    total = float(power.sum())
    if total <= 0:
        return {"effective_band_hz": {"low_5pct_energy": None, "high_95pct_energy": None}, "spectral_rolloff_hz": {"85pct": None, "95pct": None}}
    cumulative = np.cumsum(power) / total
    quantile = lambda q: float(freqs[min(len(freqs) - 1, int(np.searchsorted(cumulative, q)))])
    return {
        "effective_band_hz": {"low_5pct_energy": quantile(0.05), "high_95pct_energy": quantile(0.95)},
        "spectral_rolloff_hz": {"85pct": quantile(0.85), "95pct": quantile(0.95)},
    }


def choose_noise_span(audio: np.ndarray, rate: int, inactive_spans: list[tuple[int, int]], floor_dbfs: float) -> tuple[int, int] | None:
    if floor_dbfs < -58:
        return None
    min_len = int(rate * 0.12)
    candidates = [(a, b) for a, b in inactive_spans if b - a >= min_len]
    if not candidates:
        return None
    # Prefer a quiet but non-digital-silence span; very quiet files often have no usable static bed.
    for span in sorted(candidates, key=lambda p: p[1] - p[0], reverse=True):
        chunk = audio[span[0]:span[1]]
        if dbfs(np.sqrt(np.mean(chunk * chunk) + 1e-15)) > -58:
            return span
    return None


def analyze_reference(reference: Path, profile_path: Path, noise_out: Path | None) -> dict[str, Any]:
    audio, rate = read_audio(reference)
    if not len(audio) or rate <= 0:
        raise ValueError("Reference audio is empty or has an invalid sample rate.")
    peak = float(np.max(np.abs(audio)))
    rms = float(np.sqrt(np.mean(audio * audio) + 1e-15))
    frame_levels, hop = frame_rms(audio, rate)
    frame_db = 20 * np.log10(np.maximum(frame_levels, 1e-12))
    floor_db = float(np.percentile(frame_db, 10))
    threshold_db = float(np.clip(floor_db + 12.0, -48.0, -32.0))
    active_mask = frame_db > threshold_db
    active_spans = spans_from_mask(active_mask, hop, rate)
    inactive_spans = spans_from_mask(~active_mask, hop, rate, min_seconds=0.12)
    active_spans = merge_spans(active_spans, round(rate * 0.16))
    active_seconds_estimate = sum((b - a) / rate for a, b in active_spans)
    inactive_spans = [(a, b) for a, b in inactive_spans if (b - a) / rate >= 0.12]
    pause_durations = [round((b - a) / rate, 3) for a, b in inactive_spans if a > 0 and b < len(audio)]
    non_speech_frames = frame_db[~active_mask]
    noise_floor = float(np.percentile(non_speech_frames, 50)) if len(non_speech_frames) else floor_db

    analysis_rate = PROFILE_DEFAULTS["analysis_sample_rate_hz"]
    compact = resample(audio, rate, analysis_rate)
    speech_parts = [compact[max(0, int(a * analysis_rate / rate)):min(len(compact), int(b * analysis_rate / rate))] for a, b in active_spans]
    speech_parts = [part for part in speech_parts if len(part) >= int(analysis_rate * 0.15)]
    speech_sample = np.concatenate(speech_parts)[: analysis_rate * 45] if speech_parts else np.empty(0, dtype=np.float32)
    prosody_sample_seconds = float(len(speech_sample) / analysis_rate)

    onset_count = 0
    syllable_proxy = 0
    pitch_stats: dict[str, Any] = {"method": "librosa.yin, voiced-region estimate", "median_hz": None, "p10_hz": None, "p90_hz": None, "std_hz": None}
    if len(speech_sample) >= analysis_rate // 2:
        onset_env = librosa.onset.onset_strength(y=speech_sample, sr=analysis_rate, hop_length=256)
        onset_frames = librosa.onset.onset_detect(onset_envelope=onset_env, sr=analysis_rate, hop_length=256, backtrack=False)
        onset_count = int(len(onset_frames))
        smooth_rms, syllable_hop = frame_rms(speech_sample, analysis_rate, frame_ms=40, hop_ms=10)
        prominence = max(float(np.median(smooth_rms) * 0.12), 0.004)
        peaks, _ = find_peaks(smooth_rms, distance=max(1, round(0.075 * analysis_rate / syllable_hop)), prominence=prominence)
        syllable_proxy = int(len(peaks))
        try:
            f0 = librosa.yin(speech_sample, fmin=65, fmax=400, sr=analysis_rate, frame_length=2048, hop_length=256)
            rms_pitch, _ = frame_rms(speech_sample, analysis_rate, frame_ms=80, hop_ms=16)
            n = min(len(f0), len(rms_pitch))
            pitch_mask = (rms_pitch[:n] > max(10 ** (-45 / 20), np.percentile(rms_pitch[:n], 20))) & np.isfinite(f0[:n])
            voiced_f0 = f0[:n][pitch_mask]
            if len(voiced_f0):
                pitch_stats.update({
                    "median_hz": round(float(np.median(voiced_f0)), 1),
                    "p10_hz": round(float(np.percentile(voiced_f0, 10)), 1),
                    "p90_hz": round(float(np.percentile(voiced_f0, 90)), 1),
                    "std_hz": round(float(np.std(voiced_f0)), 1),
                })
        except Exception as exc:
            pitch_stats["warning"] = f"Pitch estimate failed: {exc}"

    spectral = spectral_metrics(speech_sample if len(speech_sample) else compact, analysis_rate)
    eff = spectral["effective_band_hz"]
    measured_low = eff["low_5pct_energy"]
    measured_high = eff["high_95pct_energy"]
    # Keep recommended receiver edges within practical handset bounds while recording the raw roll-offs above.
    radio_low = int(np.clip(measured_low if measured_low is not None else 300, 220, 500))
    radio_high = int(np.clip(measured_high if measured_high is not None else 3000, 2600, 3400))

    near_clip = float(np.mean(np.abs(audio) >= 0.98))
    clip = float(np.mean(np.abs(audio) >= 0.999))
    active_samples = np.concatenate([audio[a:b] for a, b in active_spans]) if active_spans else np.empty(0, dtype=np.float32)
    active_peak = float(np.max(np.abs(active_samples))) if len(active_samples) else peak
    noise_span = choose_noise_span(audio, rate, inactive_spans, noise_floor)
    noise_path: str | None = None
    noise_metrics: dict[str, Any] = {"available": False, "reason": "No sufficiently quiet non-speech segment with measurable bed noise was found."}
    if noise_span is not None:
        a, b = noise_span
        noise = audio[a:b]
        if noise_out is not None:
            write_audio(noise_out, noise, rate)
            noise_path = str(noise_out.resolve())
        nperseg = min(4096, max(32, len(noise)))
        noise_freqs, noise_power = signal.welch(noise[: min(len(noise), rate * 5)], fs=rate, nperseg=min(nperseg, min(len(noise), rate * 5)))
        noise_power = np.maximum(noise_power, 1e-20)
        noise_metrics = {
            "available": True,
            "slice_seconds": [round(a / rate, 3), round(b / rate, 3)],
            "duration_seconds": round((b - a) / rate, 3),
            "rms_dbfs": round(dbfs(np.sqrt(np.mean(noise * noise) + 1e-15)), 2),
            "spectral_centroid_hz": round(float(np.sum(noise_freqs * noise_power) / np.sum(noise_power)), 1),
            "spectral_flatness": round(float(np.exp(np.mean(np.log(noise_power))) / np.mean(noise_power)), 4),
            "extracted_to_file": noise_out is not None,
            "sample_path": noise_path,
        }

    profile: dict[str, Any] = {
        "schema_version": 1,
        "reference": {"path": str(reference.resolve()), "duration_seconds": round(len(audio) / rate, 3), "sample_rate_hz": rate, "channels_analyzed": 1},
        "analysis": {
            "notes": "Signal-derived estimates. Speech onset and syllable rates are proxies; verify by listening. No transcript is used to infer acoustics.",
            "rms_loudness_dbfs": round(dbfs(rms), 2),
            "frame_rms_dbfs": {"p10": round(float(np.percentile(frame_db, 10)), 2), "p50": round(float(np.percentile(frame_db, 50)), 2), "p90": round(float(np.percentile(frame_db, 90)), 2)},
            "dynamic_range_db_p90_minus_p10": round(float(np.percentile(frame_db, 90) - np.percentile(frame_db, 10)), 2),
            "peak_dbfs": round(dbfs(peak), 2),
            "clipping": {"samples_at_or_above_minus_0_18_dbfs_fraction": round(near_clip, 8), "samples_at_or_above_minus_0_01_dbfs_fraction": round(clip, 8), "active_speech_peak_dbfs": round(dbfs(active_peak), 2)},
            "estimated_noise_floor_dbfs": round(noise_floor, 2),
            "speech_gate_threshold_dbfs": round(threshold_db, 2),
            "static_bed": noise_metrics,
            "speech_activity": {"active_seconds_estimate": round(active_seconds_estimate, 3), "active_regions": [[round(a / rate, 3), round(b / rate, 3)] for a, b in active_spans], "squelch_or_pause_gap_count": len(pause_durations), "pause_gap_seconds": pause_durations, "pause_gap_median_seconds": round(float(np.median(pause_durations)), 3) if pause_durations else None, "pause_gap_p90_seconds": round(float(np.percentile(pause_durations, 90)), 3) if pause_durations else None},
            "prosody": {"analyzed_speech_seconds_capped_at_45": round(prosody_sample_seconds, 3), "speech_onset_count": onset_count, "speech_onsets_per_analyzed_second": round(onset_count / max(prosody_sample_seconds, 1e-6), 3) if onset_count else None, "syllable_nucleus_rate_proxy_per_second": round(syllable_proxy / max(prosody_sample_seconds, 1e-6), 3) if syllable_proxy else None, "syllable_proxy_method": "Prominent peaks in a smoothed short-time RMS envelope; approximate only.", "pitch_hz": pitch_stats},
            **spectral,
        },
        "radio_recommendation": {"bandpass_hz": {"low": radio_low, "high": radio_high}, "compression": {"threshold_dbfs": -25.0, "ratio": 6.0, "makeup_gain_db": 6.0}, "crunch_sample_rate_hz": 8000, "codec_bit_depth": 8, "static_bed_sample": noise_path},
    }
    profile_path.parent.mkdir(parents=True, exist_ok=True)
    profile_path.write_text(json.dumps(profile, indent=2), encoding="utf-8")
    return profile


def load_profile(path: Path | None) -> dict[str, Any]:
    if path is None:
        return {"radio_recommendation": {**PROFILE_DEFAULTS, "compression": {"threshold_dbfs": -25, "ratio": 6, "makeup_gain_db": 6}, "crunch_sample_rate_hz": 8000, "codec_bit_depth": 8}}
    if not path.exists():
        raise FileNotFoundError(f"Radio profile not found: {path}")
    return json.loads(path.read_text(encoding="utf-8"))


def call_tts_backend(text: str, output: Path, backend_path: Path, profile: dict[str, Any]) -> None:
    if not backend_path.exists():
        raise FileNotFoundError(f"TTS backend module not found: {backend_path}")
    spec = importlib.util.spec_from_file_location("radio_fx_tts_backend", backend_path)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"Could not import TTS backend module: {backend_path}")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    synthesize = getattr(module, "synthesize", None)
    if not callable(synthesize):
        raise RuntimeError("TTS backend must define synthesize(text: str, output_path: Path, profile: dict) -> None")
    synthesize(text, output, profile)


def command_synthesize(args: argparse.Namespace) -> Path:
    output = args.output.resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    profile = load_profile(args.profile)
    if args.input_audio:
        audio, rate = read_audio(args.input_audio)
        write_audio(output, audio, rate)
    else:
        text = args.text if args.text is not None else args.script.read_text(encoding="utf-8-sig")
        if not args.tts_backend:
            raise RuntimeError("Text synthesis needs --tts-backend, a Python module implementing synthesize(text, output_path, profile).")
        call_tts_backend(text, output, args.tts_backend, profile)
        if not output.exists():
            raise RuntimeError(f"TTS backend returned without creating {output}")
        # Normalize backend output to mono PCM WAV while preserving its native sample rate.
        audio, rate = read_audio(output)
        write_audio(output, audio, rate)
    print(f"Dry speech saved: {output}")
    return output


def compressor(audio: np.ndarray, rate: int, threshold_db: float, ratio: float, makeup_db: float) -> np.ndarray:
    # Track gain once per 10 ms block; interpolate per sample so long clips stay quick.
    envelope, hop = frame_rms(audio, rate, frame_ms=20, hop_ms=10)
    level_db = 20 * np.log10(np.maximum(envelope, 1e-8))
    over = np.maximum(0.0, level_db - threshold_db)
    gain_db = -over * (1.0 - 1.0 / max(1.0, ratio)) + makeup_db
    raw_gain = np.power(10.0, gain_db / 20.0)
    attack = math.exp(-hop / max(1.0, rate * 0.008))
    release = math.exp(-hop / max(1.0, rate * 0.090))
    smoothed = np.empty_like(raw_gain)
    last = 1.0
    for i, target in enumerate(raw_gain):
        coeff = attack if target < last else release
        last = coeff * last + (1.0 - coeff) * target
        smoothed[i] = last
    gain = np.interp(np.arange(len(audio)), np.arange(len(smoothed)) * hop + hop / 2, smoothed, left=smoothed[0], right=smoothed[-1])
    return (audio * gain).astype(np.float32)


def radio_bandpass(audio: np.ndarray, rate: int, low: float, high: float) -> np.ndarray:
    nyquist = rate / 2.0
    low = max(40.0, min(float(low), nyquist * 0.8))
    high = max(low + 100.0, min(float(high), nyquist * 0.94))
    sos = signal.butter(4, [low, high], btype="bandpass", fs=rate, output="sos")
    if len(audio) < 48:
        return signal.sosfilt(sos, audio).astype(np.float32)
    return signal.sosfiltfilt(sos, audio).astype(np.float32)


def mulaw_quantize(audio: np.ndarray, bits: int = 8, mu: float = 255.0) -> np.ndarray:
    levels = max(16, 2 ** int(np.clip(bits, 4, 16)) - 1)
    x = np.clip(audio, -1, 1)
    companded = np.sign(x) * np.log1p(mu * np.abs(x)) / math.log1p(mu)
    quantized = np.round((companded + 1.0) * 0.5 * levels) / levels * 2.0 - 1.0
    return (np.sign(quantized) * np.expm1(np.abs(quantized) * math.log1p(mu)) / mu).astype(np.float32)


def pinkish_static(length: int, rate: int, rng: np.random.Generator) -> np.ndarray:
    white = rng.standard_normal(max(1, length)).astype(np.float32)
    # Pink-ish spectrum followed by radio-band limiting in the caller.
    spectrum = np.fft.rfft(white)
    frequencies = np.fft.rfftfreq(len(white), 1.0 / rate)
    spectrum[1:] /= np.sqrt(np.maximum(frequencies[1:], 1.0))
    noise = np.fft.irfft(spectrum, n=len(white)).astype(np.float32)
    scale = np.sqrt(np.mean(noise * noise) + 1e-12)
    return noise / max(scale, 1e-8)


def noise_for_output(noise_path: Path | None, profile: dict[str, Any], length: int, rate: int, rng: np.random.Generator) -> np.ndarray:
    if noise_path and noise_path.exists():
        noise, noise_rate = read_audio(noise_path)
    else:
        stored = profile.get("radio_recommendation", {}).get("static_bed_sample")
        stored_path = Path(stored) if stored else None
        if stored_path and stored_path.exists():
            noise, noise_rate = read_audio(stored_path)
        else:
            noise = pinkish_static(length, rate, rng)
            noise_rate = rate
    noise = resample(noise, noise_rate, rate)
    if not len(noise):
        return np.zeros(length, dtype=np.float32)
    repeats = math.ceil(length / len(noise))
    return np.tile(noise, repeats)[:length].astype(np.float32)


def transmission_spans(audio: np.ndarray, rate: int, gap_seconds: float, threshold_dbfs: float = -48.0) -> list[tuple[int, int]]:
    levels, hop = frame_rms(audio, rate, frame_ms=20, hop_ms=10)
    gate = np.maximum(levels, 1e-12)
    active = 20 * np.log10(gate) > threshold_dbfs
    spans = spans_from_mask(active, hop, rate, min_seconds=0.04)
    spans = merge_spans(spans, round(rate * gap_seconds))
    if not spans:
        return [(0, len(audio))] if len(audio) else []
    pad = round(0.055 * rate)
    return [(max(0, a - pad), min(len(audio), b + pad)) for a, b in spans]


def add_keying_and_bed(voice: np.ndarray, rate: int, static_dbfs: float, noise_path: Path | None, profile: dict[str, Any], gap_seconds: float, seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    voice = np.asarray(voice, dtype=np.float32)
    spans = transmission_spans(voice, rate, gap_seconds)
    noise = noise_for_output(noise_path, profile, len(voice), rate, rng)
    noise = radio_bandpass(noise, rate, 650, min(3600, rate * 0.44))
    noise_rms = float(np.sqrt(np.mean(noise * noise) + 1e-12))
    noise /= max(noise_rms, 1e-8)
    speech_env, hop = frame_rms(voice, rate, frame_ms=20, hop_ms=10)
    interp_x = np.arange(len(voice))
    env = np.interp(interp_x, np.arange(len(speech_env)) * hop + hop / 2, speech_env, left=0, right=0)
    gate = 1.0 / (1.0 + np.exp(-np.clip((20 * np.log10(np.maximum(env, 1e-8)) + 43.0) / 3.5, -30, 30)))
    # Static falls about 10 dB under speech, then returns in silences and between transmissions.
    noise_gain = (10 ** (static_dbfs / 20.0)) * (1.0 - 0.68 * gate)
    out = voice + noise * noise_gain

    # Short PTT/key-up clicks and a brief gated squelch tail for each transmission.
    for start, end in spans:
        for center, amplitude in ((start, 0.11), (end, 0.075)):
            click_len = max(1, round(rate * 0.006))
            lo, hi = max(0, center), min(len(out), center + click_len)
            if hi > lo:
                t = np.arange(hi - lo) / rate
                burst = rng.standard_normal(hi - lo).astype(np.float32) * np.exp(-t * 720)
                tone = np.sin(2 * np.pi * 710 * t).astype(np.float32) * np.exp(-t * 900)
                out[lo:hi] += amplitude * (0.65 * burst + 0.35 * tone)
        tail_len = min(round(rate * 0.085), len(out) - end)
        if tail_len > 0:
            t = np.arange(tail_len) / rate
            tail = rng.standard_normal(tail_len).astype(np.float32)
            tail = radio_bandpass(tail, rate, 650, min(3600, rate * 0.44))
            tail /= max(float(np.sqrt(np.mean(tail * tail) + 1e-12)), 1e-8)
            out[end:end + tail_len] += tail * (10 ** ((static_dbfs + 2) / 20.0)) * np.exp(-t / 0.020)
    return out.astype(np.float32)


EVAL_RATE = 16000
EVAL_THRESHOLDS = {
    "mfcc_cosine_similarity_min": 0.55,
    "spectral_centroid_delta_hz_max": 450.0,
    "spectral_rolloff_85_delta_hz_max": 650.0,
    "crest_factor_delta_db_max": 4.0,
    "loudness_range_delta_db_max": 6.0,
    "f0_median_delta_hz_max": 50.0,
    "f0_iqr_delta_hz_max": 45.0,
    "syllable_rate_delta_per_second_max": 2.0,
    "rms_energy_std_delta_db_max": 4.0,
}
CLAP_RATE = 48000
CLAP_POSITIVE_TEXT = "urgent tactical military voice over noisy VHF radio transceiver with static and bandpass distortion"
CLAP_NEGATIVE_TEXT = "clean flat synthetic text-to-speech voice in a quiet studio"
_CLAP_CACHE: dict[tuple[str, str], tuple[Any, Any, Any]] = {}


def speech_region(audio: np.ndarray, rate: int) -> tuple[np.ndarray, np.ndarray, float]:
    """Return speech-focused samples, active frame levels, and estimated active seconds."""
    audio = np.asarray(audio, dtype=np.float32)
    levels, hop = frame_rms(audio, rate, frame_ms=25, hop_ms=10)
    level_db = 20.0 * np.log10(np.maximum(levels, 1e-12))
    noise_estimate = float(np.percentile(level_db, 20)) if len(level_db) else -80.0
    gate_db = max(noise_estimate + 10.0, -50.0)
    active = level_db > gate_db
    spans = merge_spans(spans_from_mask(active, hop, rate, min_seconds=0.08), round(rate * 0.18))
    spans = [(a, b) for a, b in spans if b - a >= int(rate * 0.12)]
    if not spans:
        return audio, level_db, len(audio) / max(rate, 1)
    chunks = [audio[max(0, a):min(len(audio), b)] for a, b in spans]
    active_levels = np.concatenate([level_db[max(0, a // hop):min(len(level_db), math.ceil(b / hop))] for a, b in spans])
    return np.concatenate(chunks), active_levels, sum((b - a) / rate for a, b in spans)


def summarize_audio_for_eval(audio: np.ndarray, rate: int) -> dict[str, Any]:
    compact = resample(audio, rate, EVAL_RATE)
    speech, active_db, active_seconds = speech_region(compact, EVAL_RATE)
    if not len(speech):
        raise ValueError("Audio has no samples to evaluate.")
    n_fft = 512
    hop_length = 160
    mfcc = librosa.feature.mfcc(y=speech, sr=EVAL_RATE, n_mfcc=13, n_fft=n_fft, hop_length=hop_length, n_mels=40)
    mfcc_mean = np.mean(mfcc, axis=1)
    mfcc_norm = float(np.linalg.norm(mfcc_mean))
    mfcc_mean = mfcc_mean / mfcc_norm if mfcc_norm > 1e-12 else mfcc_mean
    centroid = librosa.feature.spectral_centroid(y=speech, sr=EVAL_RATE, n_fft=n_fft, hop_length=hop_length)[0]
    rolloff = librosa.feature.spectral_rolloff(y=speech, sr=EVAL_RATE, n_fft=n_fft, hop_length=hop_length, roll_percent=0.85)[0]
    peak = float(np.max(np.abs(speech)))
    rms = float(np.sqrt(np.mean(np.square(speech)) + 1e-15))
    crest = 20.0 * math.log10(max(peak, 1e-12) / max(rms, 1e-12))
    loudness_range = float(np.percentile(active_db, 90) - np.percentile(active_db, 10)) if len(active_db) else None
    energy_std = float(np.std(active_db)) if len(active_db) else None

    # YIN is an estimate, not a voice-quality detector. Restrict the summary to energetic frames.
    f0 = librosa.yin(speech, fmin=65, fmax=400, sr=EVAL_RATE, frame_length=2048, hop_length=256)
    pitch_rms = librosa.feature.rms(y=speech, frame_length=2048, hop_length=256)[0]
    count = min(len(f0), len(pitch_rms))
    voiced_mask = pitch_rms[:count] > max(float(np.percentile(pitch_rms[:count], 20)), 0.003) if count else np.zeros(0, dtype=bool)
    voiced_f0 = f0[:count][voiced_mask & np.isfinite(f0[:count])] if count else np.asarray([], dtype=np.float32)
    if len(voiced_f0):
        f0_median = float(np.median(voiced_f0))
        f0_iqr = float(np.percentile(voiced_f0, 75) - np.percentile(voiced_f0, 25))
    else:
        f0_median = None
        f0_iqr = None

    syllable_rms, syllable_hop = frame_rms(speech, EVAL_RATE, frame_ms=40, hop_ms=10)
    prominence = max(float(np.median(syllable_rms) * 0.12), 0.003)
    peaks, _ = find_peaks(syllable_rms, distance=max(1, round(0.09 * EVAL_RATE / syllable_hop)), prominence=prominence)
    syllable_rate = float(len(peaks) / max(active_seconds, 1e-6))
    return {
        "analysis_sample_rate_hz": EVAL_RATE,
        "duration_seconds": round(len(audio) / rate, 3),
        "estimated_active_speech_seconds": round(active_seconds, 3),
        "mfcc_mean": [float(v) for v in mfcc_mean],
        "spectral_centroid_hz_mean": float(np.mean(centroid)) if len(centroid) else None,
        "spectral_rolloff_85_hz_mean": float(np.mean(rolloff)) if len(rolloff) else None,
        "crest_factor_db": crest,
        "loudness_range_p90_p10_db": loudness_range,
        "f0_median_hz": f0_median,
        "f0_iqr_hz": f0_iqr,
        "syllable_nuclei_proxy_per_second": syllable_rate,
        "short_term_rms_std_db": energy_std,
        "notes": "Speech-region detection and syllable nuclei are approximate; MFCC and spectral values also depend on spoken content and speaker identity.",
    }


def compare_audio_summaries(reference: dict[str, Any], output: dict[str, Any]) -> dict[str, Any]:
    reference_mfcc = np.asarray(reference["mfcc_mean"], dtype=np.float64)
    output_mfcc = np.asarray(output["mfcc_mean"], dtype=np.float64)
    cosine = float(np.dot(reference_mfcc, output_mfcc) / max(float(np.linalg.norm(reference_mfcc) * np.linalg.norm(output_mfcc)), 1e-12))
    values = {
        "mfcc_cosine_similarity": {"reference": None, "output": None, "delta": None, "value": cosine, "threshold": EVAL_THRESHOLDS["mfcc_cosine_similarity_min"], "pass": cosine >= EVAL_THRESHOLDS["mfcc_cosine_similarity_min"], "direction": "higher_is_better"},
        "spectral_centroid_delta_hz": _delta_metric(reference.get("spectral_centroid_hz_mean"), output.get("spectral_centroid_hz_mean"), EVAL_THRESHOLDS["spectral_centroid_delta_hz_max"]),
        "spectral_rolloff_85_delta_hz": _delta_metric(reference.get("spectral_rolloff_85_hz_mean"), output.get("spectral_rolloff_85_hz_mean"), EVAL_THRESHOLDS["spectral_rolloff_85_delta_hz_max"]),
        "crest_factor_delta_db": _delta_metric(reference.get("crest_factor_db"), output.get("crest_factor_db"), EVAL_THRESHOLDS["crest_factor_delta_db_max"]),
        "loudness_range_delta_db": _delta_metric(reference.get("loudness_range_p90_p10_db"), output.get("loudness_range_p90_p10_db"), EVAL_THRESHOLDS["loudness_range_delta_db_max"]),
        "f0_median_delta_hz": _delta_metric(reference.get("f0_median_hz"), output.get("f0_median_hz"), EVAL_THRESHOLDS["f0_median_delta_hz_max"]),
        "f0_iqr_delta_hz": _delta_metric(reference.get("f0_iqr_hz"), output.get("f0_iqr_hz"), EVAL_THRESHOLDS["f0_iqr_delta_hz_max"]),
        "syllable_rate_delta_per_second": _delta_metric(reference.get("syllable_nuclei_proxy_per_second"), output.get("syllable_nuclei_proxy_per_second"), EVAL_THRESHOLDS["syllable_rate_delta_per_second_max"]),
        "rms_energy_std_delta_db": _delta_metric(reference.get("short_term_rms_std_db"), output.get("short_term_rms_std_db"), EVAL_THRESHOLDS["rms_energy_std_delta_db_max"]),
    }
    evaluated = [metric for metric in values.values() if metric.get("pass") is not None]
    passes = sum(bool(metric["pass"]) for metric in evaluated)
    return {
        "metrics": values,
        "score_0_to_100": round(100.0 * passes / max(len(evaluated), 1), 1),
        "passed_metrics": passes,
        "evaluated_metrics": len(evaluated),
        "pass_thresholds": EVAL_THRESHOLDS,
        "interpretation": "Objective acoustic similarity only. It is not a perceptual-quality score and does not prove authentic radio performance.",
    }


def _delta_metric(reference: float | None, output: float | None, threshold: float) -> dict[str, Any]:
    if reference is None or output is None or not np.isfinite(reference) or not np.isfinite(output):
        return {"reference": reference, "output": output, "delta": None, "threshold": threshold, "pass": None}
    delta = float(output - reference)
    return {"reference": float(reference), "output": float(output), "delta": delta, "absolute_delta": abs(delta), "threshold": threshold, "pass": abs(delta) <= threshold}


def load_clap(model_name: str, device_name: str) -> tuple[Any, Any, Any, str]:
    """Load the local CLAP model lazily; downloads weights once into the HF cache."""
    try:
        import torch
        from transformers import ClapModel, ClapProcessor
    except ImportError as exc:
        raise RuntimeError(
            "Local CLAP evaluation needs PyTorch and Transformers. Install them with "
            "`python -m pip install -r requirements-local-judge.txt`."
        ) from exc
    if device_name == "auto":
        device = "cuda" if torch.cuda.is_available() else "cpu"
    else:
        device = device_name
        if device.startswith("cuda") and not torch.cuda.is_available():
            raise RuntimeError("CUDA was requested for CLAP, but this PyTorch install has no available CUDA device.")
    key = (model_name, device)
    if key not in _CLAP_CACHE:
        try:
            processor = ClapProcessor.from_pretrained(model_name)
            model = ClapModel.from_pretrained(model_name).to(device).eval()
        except Exception as exc:
            raise RuntimeError(f"Could not load local CLAP model '{model_name}': {exc}") from exc
        _CLAP_CACHE[key] = (torch, processor, model)
    torch, processor, model = _CLAP_CACHE[key]
    return torch, processor, model, device


def audio_segments(audio: np.ndarray, rate: int, segment_seconds: float, max_segments: int) -> list[np.ndarray]:
    if segment_seconds <= 0 or segment_seconds > 10.0:
        raise ValueError("--judge-segment-seconds must be greater than zero and no more than 10 seconds (CLAP window limit).")
    if max_segments < 1:
        raise ValueError("--clap-max-segments must be at least 1.")
    mono = np.asarray(audio, dtype=np.float32)
    mono = resample(mono, rate, CLAP_RATE)
    window = max(1, round(segment_seconds * CLAP_RATE))
    if len(mono) <= window:
        chunks = [mono]
    else:
        count = min(max_segments, math.ceil(len(mono) / window))
        starts = np.linspace(0, max(0, len(mono) - window), count, dtype=int)
        chunks = [mono[start:start + window] for start in starts]
    return [chunk for chunk in chunks if len(chunk)]


def clap_audio_features(audio: np.ndarray, rate: int, model_name: str, device_name: str, segment_seconds: float, max_segments: int) -> tuple[np.ndarray, int]:
    torch, processor, model, _ = load_clap(model_name, device_name)
    chunks = audio_segments(audio, rate, segment_seconds, max_segments)
    embeddings: list[np.ndarray] = []
    with torch.inference_mode():
        for chunk in chunks:
            inputs = processor(audio=chunk, sampling_rate=CLAP_RATE, return_tensors="pt", padding=True)
            inputs = {key: value.to(model.device) for key, value in inputs.items()}
            features = model.get_audio_features(**inputs)
            if hasattr(features, "pooler_output"):
                features = features.pooler_output
            features = torch.nn.functional.normalize(features, p=2, dim=-1)
            embeddings.append(features[0].detach().float().cpu().numpy())
    mean = np.mean(np.stack(embeddings), axis=0)
    mean /= max(float(np.linalg.norm(mean)), 1e-12)
    return mean.astype(np.float32), len(chunks)


def clap_text_features(texts: list[str], model_name: str, device_name: str) -> np.ndarray:
    torch, processor, model, _ = load_clap(model_name, device_name)
    inputs = processor(text=texts, return_tensors="pt", padding=True)
    inputs = {key: value.to(model.device) for key, value in inputs.items()}
    with torch.inference_mode():
        features = model.get_text_features(**inputs)
        if hasattr(features, "pooler_output"):
            features = features.pooler_output
        features = torch.nn.functional.normalize(features, p=2, dim=-1)
    return features.detach().float().cpu().numpy()


def urgency_score(reference: dict[str, Any], output: dict[str, Any]) -> dict[str, Any]:
    comparisons = {}
    for metric, key in (
        ("pitch_variation", "f0_iqr_hz"),
        ("speech_rate", "syllable_nuclei_proxy_per_second"),
        ("energy_variation", "short_term_rms_std_db"),
    ):
        ref = reference.get(key)
        out = output.get(key)
        if ref is None or out is None or not np.isfinite(ref) or not np.isfinite(out):
            comparisons[metric] = {"reference": ref, "output": out, "match_0_to_100": None}
            continue
        scale = max(abs(float(ref)) * 0.5, 5.0 if key != "syllable_nuclei_proxy_per_second" else 0.5)
        closeness = max(0.0, 1.0 - abs(float(out) - float(ref)) / scale)
        comparisons[metric] = {"reference": float(ref), "output": float(out), "absolute_delta": abs(float(out) - float(ref)), "match_0_to_100": round(100 * closeness, 1)}
    available = [v["match_0_to_100"] for v in comparisons.values() if v["match_0_to_100"] is not None]
    return {
        "score_0_to_100": round(float(np.mean(available)), 1) if available else 0.0,
        "metrics": comparisons,
        "interpretation": "Heuristic prosody similarity from pitch variation, speech-rate proxy, and short-term energy variation; not a validated emotion detector.",
    }


def local_clap_judge(reference_audio: np.ndarray, reference_rate: int, output_audio: np.ndarray, output_rate: int,
                     model_name: str, device_name: str, segment_seconds: float, max_segments: int) -> dict[str, Any]:
    _, _, _, resolved_device = load_clap(model_name, device_name)
    ref_embedding, ref_count = clap_audio_features(reference_audio, reference_rate, model_name, device_name, segment_seconds, max_segments)
    out_embedding, out_count = clap_audio_features(output_audio, output_rate, model_name, device_name, segment_seconds, max_segments)
    raw_cosine = float(np.clip(np.dot(ref_embedding, out_embedding), -1.0, 1.0))
    # CLAP cosine ranges are model-dependent; map a conservative -0.1..0.6 window to 0..100.
    reference_match = float(np.clip((raw_cosine + 0.1) / 0.7 * 100.0, 0.0, 100.0))
    texts = [
        CLAP_POSITIVE_TEXT,
        "urgent soldier speaking clipped commands over a crackling handheld military radio",
        "real tactical radio voice with narrowband distortion, static, and brief transmissions",
        CLAP_NEGATIVE_TEXT,
        "monotone artificial voice speaking clearly with no background noise",
    ]
    text_embeddings = clap_text_features(texts, model_name, device_name)
    similarities = text_embeddings @ out_embedding
    positive = float(np.mean(similarities[:3]))
    negative = float(np.mean(similarities[3:]))
    contrast = positive - negative
    # A smooth contrast score prevents tiny cosine changes from dominating the total.
    text_score = float(100.0 / (1.0 + math.exp(-12.0 * (contrast - 0.02))))
    return {
        "backend": "local-clap",
        "model": model_name,
        "device": resolved_device,
        "reference_audio_embedding_cosine": raw_cosine,
        "reference_audio_similarity_0_to_100": round(reference_match, 1),
        "positive_text_similarity_mean": positive,
        "negative_text_similarity_mean": negative,
        "positive_negative_contrast": contrast,
        "radio_texture_score_0_to_100": round(text_score, 1),
        "descriptors": {"positive": texts[:3], "negative": texts[3:]},
        "segments": {"reference": ref_count, "output": out_count, "segment_seconds": segment_seconds},
        "caveat": "CLAP is a semantic similarity proxy, not a trained human listener or a reliable detector of performance quality. Similarity across different speech content, speakers, and clip lengths is especially weak evidence.",
    }


def evaluate_audio(reference_path: Path, output_path: Path, clap_model: str, clap_device: str,
                   judge_segment_seconds: float, clap_max_segments: int) -> dict[str, Any]:
    reference_audio, reference_rate = read_audio(reference_path)
    output_audio, output_rate = read_audio(output_path)
    reference_summary = summarize_audio_for_eval(reference_audio, reference_rate)
    output_summary = summarize_audio_for_eval(output_audio, output_rate)
    comparison = compare_audio_summaries(reference_summary, output_summary)
    clap_result = local_clap_judge(reference_audio, reference_rate, output_audio, output_rate, clap_model, clap_device, judge_segment_seconds, clap_max_segments)
    urgency = urgency_score(reference_summary, output_summary)
    # Explicit weighted composite. All components are heuristic; report them separately too.
    perceptual_score = (
        0.35 * clap_result["radio_texture_score_0_to_100"]
        + 0.20 * clap_result["reference_audio_similarity_0_to_100"]
        + 0.20 * comparison["score_0_to_100"]
        + 0.25 * urgency["score_0_to_100"]
    )
    return {
        "schema_version": 2,
        "reference_path": str(reference_path.resolve()),
        "output_path": str(output_path.resolve()),
        "objective": {"reference": reference_summary, "output": output_summary, **comparison},
        "perceptual_judge": clap_result,
        "urgency_prosody": urgency,
        "perceptual_score": round(perceptual_score, 1),
        "score_weights": {"clap_radio_texture": 0.35, "clap_reference_similarity": 0.20, "objective_acoustic_match": 0.20, "urgency_prosody_match": 0.25},
        "score_limitation": "Composite is an engineering heuristic for comparing iterations, not an objective measure of realism or a substitute for listening.",
    }


def command_evaluate(args: argparse.Namespace) -> dict[str, Any]:
    if not args.reference.exists():
        raise FileNotFoundError(f"Reference audio not found: {args.reference}")
    if not args.output.exists():
        raise FileNotFoundError(f"Radio output not found: {args.output}")
    report = evaluate_audio(args.reference, args.output, args.clap_model, args.clap_device, args.judge_segment_seconds, args.clap_max_segments)
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2, allow_nan=False), encoding="utf-8")
    print(f"Evaluation report saved: {args.report.resolve()}")
    print(f"Perceptual proxy score: {report['perceptual_score']:.1f}/100 (CLAP + local acoustic/prosody metrics)")
    print(f"CLAP radio-texture contrast: {report['perceptual_judge']['radio_texture_score_0_to_100']:.1f}/100")
    print(f"Urgency/prosody match: {report['urgency_prosody']['score_0_to_100']:.1f}/100")
    return report


def command_process(args: argparse.Namespace) -> Path:
    ffmpeg = shutil.which("ffmpeg") if args.mp3 else None
    if args.mp3 and not ffmpeg:
        raise RuntimeError("MP3 export requested, but ffmpeg was not found on PATH.")
    profile = load_profile(args.profile)
    rec = profile.get("radio_recommendation", {})
    band = rec.get("bandpass_hz", {})
    if args.noise is not None and not args.noise.exists():
        raise FileNotFoundError(f"Static/noise sample not found: {args.noise}")
    audio, input_rate = read_audio(args.input)
    if not len(audio) or input_rate <= 0:
        raise ValueError("Dry voice audio is empty or has an invalid sample rate.")
    work_rate = int(args.work_rate or max(16000, min(input_rate, 48000)))
    audio = resample(audio, input_rate, work_rate)
    if not 0.5 <= args.speech_rate <= 2.0:
        raise ValueError("Speech rate must be between 0.5 and 2.0.")
    if abs(args.speech_rate - 1.0) > 1e-6:
        audio = librosa.effects.time_stretch(audio, rate=float(args.speech_rate)).astype(np.float32)
    low = args.low_cut if args.low_cut is not None else band.get("low", 300)
    high = args.high_cut if args.high_cut is not None else band.get("high", 3000)
    audio = radio_bandpass(audio, work_rate, low, high)
    comp = rec.get("compression", {})
    audio = compressor(audio, work_rate, args.threshold if args.threshold is not None else comp.get("threshold_dbfs", -25), args.ratio if args.ratio is not None else comp.get("ratio", 6), args.makeup if args.makeup is not None else comp.get("makeup_gain_db", 6))
    audio = 0.82 * np.tanh(float(args.overdrive) * audio)
    crunch_rate = int(args.crunch_rate or rec.get("crunch_sample_rate_hz", 8000))
    bits = int(args.bit_depth if args.bit_depth is not None else rec.get("codec_bit_depth", 8))
    crunchy = resample(audio, work_rate, crunch_rate)
    crunchy = mulaw_quantize(crunchy, bits)
    audio = resample(crunchy, crunch_rate, args.output_rate)
    profile_rate = args.output_rate
    audio = add_keying_and_bed(audio, profile_rate, args.static_dbfs, args.noise, profile, args.transmission_gap, args.seed)
    # Safe final headroom; avoid normalizing noise between transmissions to speech peaks.
    peak = float(np.max(np.abs(audio))) if len(audio) else 0.0
    if peak > 0.98:
        audio *= 0.98 / peak
    write_audio(args.output, audio, profile_rate)
    print(f"Processed radio audio saved: {args.output.resolve()} ({profile_rate} Hz mono)")
    if args.mp3:
        command = [ffmpeg, "-y", "-i", str(args.output.resolve()), "-codec:a", "libmp3lame", "-q:a", "3", str(args.mp3.resolve())]
        subprocess.run(command, check=True, capture_output=True, text=True)
        print(f"MP3 saved: {args.mp3.resolve()}")
    return args.output


def add_synthesis_inputs(parser: argparse.ArgumentParser) -> None:
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--input-audio", type=Path, help="Clean WAV/MP3 to use directly as the dry voice source.")
    group.add_argument("--text", help="Text to synthesize through the selected backend.")
    group.add_argument("--script", type=Path, help="UTF-8 text file containing the target script.")
    parser.add_argument("--tts-backend", type=Path, help="Python backend module exporting synthesize(text, output_path, profile). Required for --text/--script.")
    parser.add_argument("--profile", type=Path, help="Analyzed radio_profile.json passed to the TTS backend.")
    parser.add_argument("--output", type=Path, default=Path("dry_voice.wav"))


def add_process_options(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("--input", type=Path, required=True, help="Dry WAV produced by synthesize.")
    parser.add_argument("--profile", type=Path, help="Acoustic profile produced by analyze; sensible defaults are used when omitted.")
    parser.add_argument("--noise", type=Path, help="Optional extracted static sample WAV.")
    parser.add_argument("--output", type=Path, default=Path("radio_out.wav"))
    parser.add_argument("--mp3", type=Path, help="Also export MP3 (requires FFmpeg on PATH).")
    parser.add_argument("--low-cut", type=float, help="Override profile high-pass edge in Hz.")
    parser.add_argument("--high-cut", type=float, help="Override profile low-pass edge in Hz.")
    parser.add_argument("--threshold", type=float, help="Compressor threshold in dBFS.")
    parser.add_argument("--ratio", type=float, help="Compressor ratio.")
    parser.add_argument("--makeup", type=float, help="Compressor makeup gain in dB.")
    parser.add_argument("--overdrive", type=float, default=1.65, help="Soft-clipping drive multiplier (default 1.65).")
    parser.add_argument("--speech-rate", type=float, default=1.0, help="Pitch-preserving playback-rate multiplier (default 1.0).")
    parser.add_argument("--crunch-rate", type=int, help="Narrow-channel sample rate before upsampling (default 8000 Hz).")
    parser.add_argument("--bit-depth", type=int, help="Companded codec quantization depth (default 8 bits).")
    parser.add_argument("--output-rate", type=int, default=24000, help="Final WAV sample rate (default 24000 Hz).")
    parser.add_argument("--work-rate", type=int, help="Internal DSP sample rate (default: clamp input rate to 16–48 kHz).")
    parser.add_argument("--static-dbfs", type=float, default=-38.0, help="Reference static bed level in dBFS (default -38).")
    parser.add_argument("--transmission-gap", type=float, default=0.9, help="Silence duration that separates PTT transmissions, in seconds.")
    parser.add_argument("--seed", type=int, default=411, help="Noise/key-click seed for repeatable DSP.")


def process_args_for_run(dry: Path, profile: Path, noise: Path | None, output: Path, args: argparse.Namespace, mp3: Path | None, knobs: dict[str, float] | None = None) -> argparse.Namespace:
    knobs = knobs or {}
    return argparse.Namespace(
        input=dry,
        profile=profile,
        noise=noise,
        output=output,
        mp3=mp3,
        low_cut=knobs.get("filter_low_hz"),
        high_cut=knobs.get("filter_high_hz"),
        threshold=knobs.get("threshold_dbfs"),
        ratio=knobs.get("compression_ratio"),
        makeup=knobs.get("makeup_gain_db"),
        overdrive=knobs.get("overdrive", 1.65),
        speech_rate=knobs.get("speech_rate", 1.0),
        crunch_rate=None,
        bit_depth=None,
        output_rate=24000,
        work_rate=None,
        static_dbfs=knobs.get("static_dbfs", args.static_dbfs),
        transmission_gap=0.9,
        seed=args.seed,
    )


def write_evaluation_report(path: Path, report: dict[str, Any]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(report, indent=2, allow_nan=False), encoding="utf-8")


def deterministic_tuning_updates(report: dict[str, Any], knobs: dict[str, float], profile: dict[str, Any], static_default: float) -> dict[str, float]:
    """Make small, repeatable DSP changes based on measured sub-scores and deltas."""
    next_knobs = dict(knobs)
    recommendation = profile.get("radio_recommendation", {})
    band = recommendation.get("bandpass_hz", {})
    compression = recommendation.get("compression", {})
    low = next_knobs.get("filter_low_hz", float(band.get("low", 300)))
    high = next_knobs.get("filter_high_hz", float(band.get("high", 3000)))
    texture = report["perceptual_judge"]["radio_texture_score_0_to_100"]
    if texture < 65.0:
        # Small steps favor recognizably narrowband radio coloration while preserving speech body.
        next_knobs["filter_low_hz"] = float(np.clip(low + 15.0, 260.0, 600.0))
        next_knobs["filter_high_hz"] = float(np.clip(high - 80.0, 2200.0, 3400.0))
        next_knobs["overdrive"] = float(np.clip(next_knobs.get("overdrive", 1.65) + 0.08, 0.8, 2.6))
        next_knobs["static_dbfs"] = float(np.clip(next_knobs.get("static_dbfs", static_default) + 1.0, -55.0, -30.0))

    urgency = report["urgency_prosody"]
    if urgency["score_0_to_100"] < 70.0:
        rate_metric = urgency["metrics"].get("speech_rate", {})
        ref_rate = rate_metric.get("reference")
        out_rate = rate_metric.get("output")
        rate = next_knobs.get("speech_rate", 1.0)
        # Follow the measured reference direction with a bounded 3% adjustment per pass.
        if ref_rate is not None and out_rate is not None and abs(ref_rate - out_rate) > 0.08:
            rate += 0.03 if out_rate < ref_rate else -0.03
        next_knobs["speech_rate"] = float(np.clip(rate, 0.85, 1.15))
        next_knobs["compression_ratio"] = float(np.clip(next_knobs.get("compression_ratio", float(compression.get("ratio", 6))) + 0.4, 2.0, 9.0))

    if next_knobs.get("filter_low_hz", low) >= next_knobs.get("filter_high_hz", high) - 100:
        next_knobs["filter_low_hz"] = low
        next_knobs["filter_high_hz"] = high
    return next_knobs


def persist_tuned_profile(path: Path, profile: dict[str, Any], knobs: dict[str, float], iteration: int, score: float) -> None:
    recommendation = profile.setdefault("radio_recommendation", {})
    band = recommendation.setdefault("bandpass_hz", {})
    compression = recommendation.setdefault("compression", {})
    band["low"] = knobs.get("filter_low_hz", band.get("low", 300))
    band["high"] = knobs.get("filter_high_hz", band.get("high", 3000))
    compression["threshold_dbfs"] = knobs.get("threshold_dbfs", compression.get("threshold_dbfs", -25))
    compression["ratio"] = knobs.get("compression_ratio", compression.get("ratio", 6))
    compression["makeup_gain_db"] = knobs.get("makeup_gain_db", compression.get("makeup_gain_db", 6))
    profile["local_perceptual_tuning"] = {
        "backend": "local-clap-and-acoustic-heuristics",
        "last_iteration": iteration,
        "last_perceptual_score_0_to_100": score,
        "active_process_settings": dict(knobs),
        "note": "These settings are deterministic heuristic updates; inspect listening results before adopting them as a preferred preset.",
    }
    path.write_text(json.dumps(profile, indent=2, allow_nan=False), encoding="utf-8")


def command_run(args: argparse.Namespace) -> None:
    if (args.text is not None or args.script is not None) and args.tts_backend is None:
        raise RuntimeError("run with --text/--script requires --tts-backend. Use --target-audio to skip TTS.")
    if args.mp3 and not shutil.which("ffmpeg"):
        raise RuntimeError("MP3 export requested, but ffmpeg was not found on PATH. Install FFmpeg or rerun without --mp3.")
    auto_tune_count = args.auto_tune or 0
    output_dir = args.output_dir.resolve()
    output_dir.mkdir(parents=True, exist_ok=True)
    profile_path = args.profile.resolve() if args.profile else output_dir / "radio_profile.json"
    noise_path = args.noise_out.resolve() if args.noise_out else output_dir / "reference_noise.wav"
    profile = analyze_reference(args.reference, profile_path, noise_path)
    usable_noise = noise_path if profile["analysis"]["static_bed"]["available"] else None

    if not auto_tune_count:
        dry = command_synthesize(argparse.Namespace(
            input_audio=args.target_audio,
            text=args.text,
            script=args.script,
            tts_backend=args.tts_backend,
            profile=profile_path,
            output=output_dir / "dry_voice.wav",
        ))
        radio_path = output_dir / "radio_out.wav"
        command_process(process_args_for_run(dry, profile_path, usable_noise, radio_path, args, output_dir / "radio_out.mp3" if args.mp3 else None))
        if args.evaluate:
            eval_args = argparse.Namespace(
                reference=args.reference,
                output=radio_path,
                report=output_dir / "eval_report.json",
                clap_model=args.clap_model,
                clap_device=args.clap_device,
                judge_segment_seconds=args.judge_segment_seconds,
                clap_max_segments=args.clap_max_segments,
            )
            command_evaluate(eval_args)
        print(f"All stages complete. Profile, dry speech, and radio output are in: {output_dir}")
        return

    knobs: dict[str, float] = {}
    attempts: list[dict[str, Any]] = []
    best: tuple[float, int, Path, Path, dict[str, Any]] | None = None
    dry = command_synthesize(argparse.Namespace(
        input_audio=args.target_audio,
        text=args.text,
        script=args.script,
        tts_backend=args.tts_backend,
        profile=profile_path,
        output=output_dir / "dry_voice.wav",
    ))
    for iteration in range(1, auto_tune_count + 1):
        iteration_dir = output_dir / "iterations" / f"iteration-{iteration:02d}"
        iteration_dir.mkdir(parents=True, exist_ok=True)
        iteration_dry = iteration_dir / "dry_voice.wav"
        shutil.copy2(dry, iteration_dry)
        radio_path = iteration_dir / "radio_out.wav"
        command_process(process_args_for_run(iteration_dry, profile_path, usable_noise, radio_path, args, iteration_dir / "radio_out.mp3" if args.mp3 else None, knobs))
        report = evaluate_audio(args.reference, radio_path, args.clap_model, args.clap_device, args.judge_segment_seconds, args.clap_max_segments)
        report["iteration"] = iteration
        report["process_settings"] = {
            "filter_low_hz": knobs.get("filter_low_hz", profile.get("radio_recommendation", {}).get("bandpass_hz", {}).get("low", 300)),
            "filter_high_hz": knobs.get("filter_high_hz", profile.get("radio_recommendation", {}).get("bandpass_hz", {}).get("high", 3000)),
            "threshold_dbfs": knobs.get("threshold_dbfs", profile.get("radio_recommendation", {}).get("compression", {}).get("threshold_dbfs", -25)),
            "compression_ratio": knobs.get("compression_ratio", profile.get("radio_recommendation", {}).get("compression", {}).get("ratio", 6)),
            "makeup_gain_db": knobs.get("makeup_gain_db", profile.get("radio_recommendation", {}).get("compression", {}).get("makeup_gain_db", 6)),
            "overdrive": knobs.get("overdrive", 1.65),
            "static_dbfs": knobs.get("static_dbfs", args.static_dbfs),
            "speech_rate": knobs.get("speech_rate", 1.0),
        }
        report_path = iteration_dir / "eval_report.json"
        write_evaluation_report(report_path, report)
        score = float(report["perceptual_score"])
        attempts.append({"iteration": iteration, "report_path": str(report_path.resolve()), "perceptual_score": score})
        previous_best_score = best[0] if best is not None else None
        if best is None or score > best[0]:
            best = (score, iteration, iteration_dry, radio_path, report)
        print(f"Auto-tune iteration {iteration}/{auto_tune_count}: local perceptual proxy {score:.1f}/100; CLAP texture {report['perceptual_judge']['radio_texture_score_0_to_100']:.1f}; urgency/prosody {report['urgency_prosody']['score_0_to_100']:.1f}")
        if previous_best_score is not None and score < previous_best_score:
            print(f"Score fell from the best prior iteration ({previous_best_score:.1f} to {score:.1f}); stopping to preserve the better candidate.")
            break
        if score >= args.target_score:
            print(f"Target score {args.target_score:g}/100 reached.")
            break
        next_knobs = deterministic_tuning_updates(report, knobs, profile, args.static_dbfs)
        if next_knobs == knobs:
            print("No bounded deterministic update applies; stopping early.")
            break
        knobs = next_knobs
        persist_tuned_profile(profile_path, profile, knobs, iteration, score)

    if best is None:
        raise RuntimeError("Auto-tune produced no evaluation score; iteration files are preserved for review.")
    best_score, best_iteration, best_dry, best_radio, best_report = best
    shutil.copy2(best_dry, output_dir / "dry_voice.wav")
    shutil.copy2(best_radio, output_dir / "radio_out.wav")
    if args.mp3:
        best_mp3 = best_radio.with_suffix(".mp3")
        if best_mp3.exists():
            shutil.copy2(best_mp3, output_dir / "radio_out.mp3")
    best_report["auto_tune"] = {
        "requested_max_iterations": auto_tune_count,
        "target_score_0_to_100": args.target_score,
        "selected_iteration": best_iteration,
        "selected_score": best_score,
        "iterations": attempts,
        "note": "Iteration files are retained under output_dir/iterations; root radio_out.wav is the highest-scoring local heuristic result.",
    }
    write_evaluation_report(output_dir / "eval_report.json", best_report)
    persist_tuned_profile(profile_path, profile, best_report.get("process_settings", {}), best_iteration, best_score)
    print(f"Selected iteration {best_iteration} ({best_score:.1f}/100). Final audio and report are in: {output_dir}")


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(prog="radio_fx.py", description="Analyze a radio reference, prepare dry speech, and process tactical radio comms.")
    sub = parser.add_subparsers(dest="command", required=True)

    analyze = sub.add_parser("analyze", help="Measure acoustic/prosody features and save a JSON profile.")
    analyze.add_argument("--reference", type=Path, required=True, help="Reference MP3/WAV/FLAC audio.")
    analyze.add_argument("--profile", type=Path, default=Path("radio_profile.json"))
    analyze.add_argument("--noise-out", type=Path, help="Optionally extract a non-speech static/squelch slice.")

    synth = sub.add_parser("synthesize", help="Produce clean dry speech or convert clean source audio to dry_voice.wav.")
    add_synthesis_inputs(synth)

    process = sub.add_parser("process", help="Apply the tactical handset DSP to a dry WAV.")
    add_process_options(process)

    evaluate = sub.add_parser("evaluate", help="Compare processed radio audio using a fully local CLAP and acoustic/prosody evaluator.")
    evaluate.add_argument("--reference", type=Path, required=True, help="Reference GWOT radio recording (WAV/MP3/FLAC).")
    evaluate.add_argument("--output", type=Path, default=Path("radio_out.wav"), help="Processed radio output WAV.")
    evaluate.add_argument("--report", type=Path, default=Path("eval_report.json"), help="JSON evaluation report path.")
    add_local_judge_options(evaluate)

    run = sub.add_parser("run", help="Run analyze, synthesize, and process end to end.")
    run.add_argument("--reference", type=Path, required=True)
    target = run.add_mutually_exclusive_group(required=True)
    target.add_argument("--target-audio", type=Path, help="Clean target WAV/MP3; converted to dry WAV without radio effects.")
    target.add_argument("--text", help="Target script text.")
    target.add_argument("--script", type=Path, help="UTF-8 target script file.")
    run.add_argument("--tts-backend", type=Path, help="Python backend module exporting synthesize(text, output_path, profile); required for text/script.")
    run.add_argument("--output-dir", type=Path, default=Path("radio_fx_output"))
    run.add_argument("--profile", type=Path, help="Profile output/read path (default: output-dir/radio_profile.json).")
    run.add_argument("--noise-out", type=Path, help="Static slice output (default: output-dir/reference_noise.wav).")
    run.add_argument("--mp3", action="store_true", help="Also export processed MP3 (requires FFmpeg on PATH).")
    run.add_argument("--seed", type=int, default=411)
    run.add_argument("--static-dbfs", type=float, default=-38.0)
    run.add_argument("--eval", dest="evaluate", action="store_true", help="Write eval_report.json using the local CLAP judge and acoustic/prosody metrics.")
    add_local_judge_options(run)
    run.add_argument("--auto-tune", type=int, metavar="N", help="Run up to N local evaluate/tune iterations after one synthesis pass (1–10); no API credentials needed.")
    run.add_argument("--target-score", type=float, default=75.0, help="Stop auto-tuning when the local perceptual proxy reaches this score (0–100; default: 75).")
    return parser


def add_local_judge_options(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("--clap-model", default="laion/clap-htsat-unfused", help="Hugging Face CLAP model ID or local model directory (default: laion/clap-htsat-unfused).")
    parser.add_argument("--clap-device", choices=("auto", "cpu", "cuda"), default="auto", help="Local inference device (default: auto selects CUDA when available).")
    parser.add_argument("--judge-segment-seconds", type=float, default=10.0, help="Maximum CLAP window length, 0–10 seconds (default: 10).")
    parser.add_argument("--clap-max-segments", type=int, default=8, help="Maximum evenly spaced audio windows per file (default: 8).")


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        if args.command == "analyze":
            profile = analyze_reference(args.reference, args.profile, args.noise_out)
            print(f"Acoustic profile saved: {args.profile.resolve()}")
            if args.noise_out and not profile["analysis"]["static_bed"]["available"]:
                print("No usable non-speech static bed found; process will synthesize a band-limited static bed.", file=sys.stderr)
            return 0
        if args.command == "synthesize":
            command_synthesize(args)
            return 0
        if args.command == "process":
            command_process(args)
            return 0
        if args.command == "evaluate":
            command_evaluate(args)
            return 0
        if args.command == "run":
            if args.auto_tune is not None and not 1 <= args.auto_tune <= 10:
                raise ValueError("--auto-tune N must be between 1 and 10.")
            if not 0.0 <= args.target_score <= 100.0:
                raise ValueError("--target-score must be between 0 and 100.")
            if args.judge_segment_seconds <= 0 or args.judge_segment_seconds > 10.0:
                raise ValueError("--judge-segment-seconds must be greater than zero and no more than 10.")
            if args.clap_max_segments < 1:
                raise ValueError("--clap-max-segments must be at least 1.")
            command_run(args)
            return 0
    except (OSError, RuntimeError, ValueError, subprocess.CalledProcessError, json.JSONDecodeError) as exc:
        print(f"radio_fx: error: {exc}", file=sys.stderr)
        return 2
    return 1


if __name__ == "__main__":
    raise SystemExit(main())

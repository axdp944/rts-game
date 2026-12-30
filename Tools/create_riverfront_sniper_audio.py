"""Master user-approved real-recorded sniper rifle SFX (M40A5, SVD) and US Sniper dialogue.

Weapon SFX (--sfx-only, run with Intermediate\\ApacheArtPython\\Scripts\\python.exe):
  - SW_M40Shot01..03.wav : Real M24 sniper rifle whip-crack + long outdoor tail (Freesound #351777, CC0)
  - SW_SVDShot01..03.wav : Real sharp echoey outdoor rifle crack (Freesound #815476, CC0)
"""

from __future__ import annotations

import argparse
import array
import base64
import io
import json
import os
import wave
from pathlib import Path

try:
    import numpy as np
except ImportError:
    np = None  # Pure-stdlib path handles --voices-only when running under system Python with google-genai

ROOT = Path(__file__).resolve().parents[1]
AUDIO_DIR = ROOT / "Tools/RiverfrontAudio"
PROFILES_FILE = AUDIO_DIR / "voice_profiles.json"
REVIEW_DIR = ROOT / "ReferenceArchive/Riverfront/SniperEquipment/audio-reviews"
RATE = 48_000
TTS_MODEL = "gemini-3.8-flash-tts"

SNIPER_VOICES_SPEC = {
    "shooter": {
        "display_name": "USMC Scout Sniper Shooter",
        "gender": "male",
        "language_code": "en-US",
        "prompt": (
            "A 31-year-old American male Marine scout sniper with a deep, calm, steady, "
            "slightly gravelly baritone voice, speaking quietly and deliberately in a hushed, "
            "controlled tone from a concealed sniper hide."
        ),
    },
    "spotter": {
        "display_name": "USMC Scout Sniper Spotter",
        "gender": "male",
        "language_code": "en-US",
        "prompt": (
            "A 27-year-old American male Marine scout sniper spotter with a crisp, focused, "
            "understated mid-baritone voice, speaking in a tight, measured, low-volume tactical "
            "cadence beside his shooter."
        ),
    },
}

# 10 authentic call/reply pairs (moods: 1-6 General, 7 HealthyOnly, 8-10 UnderPressure)
SNIPER_DIALOGUE = [
    # 01 - General (wind & mil hold)
    (1, "spotter", "calm, quiet, focused tactical whisper",
     "Target at four hundred, half-value wind right to left. Hold one mil right.",
     "shooter", "low, steady, controlled breath",
     "Got him in the glass. Sending."),
    # 02 - General (target callout)
    (2, "spotter", "quiet, crisp, understated urgency",
     "Two movers by the mud wall, bearing zero-four-zero. Lead the one with the machine gun.",
     "shooter", "calm, deadpan, focused",
     "Tracked. Standby."),
    # 03 - General (hit confirmation)
    (3, "shooter", "quiet, matter-of-fact, steady",
     "Impact. He's down.",
     "spotter", "composed, analytical, hushed",
     "Good hit. Center mass. Scanning left for his buddy."),
    # 04 - General (wind shift)
    (4, "spotter", "low, measured, technical",
     "Wind's picking up, call it six knots from three o'clock. Dial up half a mil.",
     "shooter", "calm, quiet confirmation",
     "Copy. Dialed in. Ready."),
    # 05 - General (rooftop lane)
    (5, "shooter", "hushed, disciplined, steady",
     "Got a clean lane on that rooftop. Clear to engage?",
     "spotter", "quiet, firm authorization",
     "Clear. Take him when you have it."),
    # 06 - General (splash correction)
    (6, "spotter", "crisp, quiet correction",
     "Splash just high-left. Come down point-two, hold right edge.",
     "shooter", "steady, unhurried, low voice",
     "Roger. Cycling bolt."),
    # 07 - HealthyOnly (calm overwatch)
    (7, "spotter", "relaxed yet alert hushed tone",
     "Sector's quiet. Optics look good across the ridge.",
     "shooter", "low, calm, patient",
     "Copy. Staying low. Keep glassing that compound."),
    # 08 - UnderPressure (spotted / incoming fire)
    (8, "spotter", "tense, urgent low shout",
     "They saw our flash! Rounds coming in — stay flat!",
     "shooter", "tense, controlled grit",
     "Copy, hugging dirt. Keep eyes on their flank."),
    # 09 - UnderPressure (close threat / spotter M4)
    (9, "spotter", "sharp, urgent tactical bark",
     "Hostiles pushing close! Switching to my M4!",
     "shooter", "firm, focused under pressure",
     "Keep 'em off us! I'm staying on the M40!"),
    # 10 - UnderPressure (compromised hide)
    (10, "shooter", "tense, decisive, low voice",
     "Hide's compromised. We displace after this shot.",
     "spotter", "sharp, steady confirmation",
     "Roger. Ready to break contact on your mark."),
    # 11 - General (mirage / wind read)
    (11, "spotter", "quiet, analytical, measured",
     "Mirage is boiling left to right across the creek. Favor half a mil upwind.",
     "shooter", "calm, steady, hushed",
     "Seen it. Holding left edge. Stand by."),
    # 12 - General (machine gunner priority)
    (12, "spotter", "crisp, low tactical focus",
     "PKM gunner setting up behind the rocks, three-sixty metres. He's your priority.",
     "shooter", "low, deliberate, unhurried",
     "Got his bipod. Waiting for him to settle."),
    # 13 - General (patience / breathing)
    (13, "shooter", "hushed, controlled breath",
     "He ducked behind the berm. Holding on the gap.",
     "spotter", "calm, patient, quiet",
     "Take your time. He'll peek again."),
    # 14 - General (technical / heavy weapon)
    (14, "spotter", "focused, quiet, crisp",
     "Gunner in the truck bed, bearing zero-eight-five. Four-ten metres, slight headwind.",
     "shooter", "deep, steady confirmation",
     "On the gunner. Breaking the shot."),
    # 15 - HealthyOnly (long patience overwatch)
    (15, "shooter", "relaxed, quiet, dry calm",
     "Nothing moving down by the bridge yet. Eyes still good?",
     "spotter", "quiet, steady, observant",
     "Still glassing. Tree line's quiet for now."),
    # 16 - UnderPressure (incoming suppression)
    (16, "spotter", "urgent, hushed, tight cadence",
     "Heavy rounds walking toward our ridge! Keep your head down!",
     "shooter", "gritty, controlled, steady",
     "Copy. Staying pressed in. Call me a lane when it lifts."),
]


# =============================================================================
# Real-Recorded FirearmLib Sniper Rifle Mastering (FFmpeg SoX + 64-bit Biquad)
# =============================================================================

RAW_AUDIO_DIR = ROOT / "Intermediate/RiverfrontSources/AudioRaw"
FIREARM_LIB = RAW_AUDIO_DIR / "FirearmLib/Prepared SFX Library"
FFMPEG = ROOT / "Intermediate/ApacheArtPython/Lib/site-packages/imageio_ffmpeg/binaries/ffmpeg-win-x86_64-v9.0.2.exe"


def _load_real_mono_48k(path: Path) -> np.ndarray:
    """Extract channel 0 ONLY (zero stereo comb-filtering) resampled via FFmpeg SoX to 48 kHz."""
    import subprocess
    if not path.is_file():
        raise FileNotFoundError(f"Missing FirearmLib recording: {path}")
    raw = subprocess.check_output([
        str(FFMPEG), "-v", "error",
        "-i", str(path),
        "-af", f"pan=mono|c0=c0,aresample={RATE}:filter_size=64:phase_shift=12:cutoff=0.97",
        "-ac", "1", "-ar", str(RATE), "-f", "f32le", "-",
    ])
    x = np.frombuffer(raw, dtype=np.float32).astype(np.float64)
    return x - np.mean(x)


def _ffmpeg_eq(x: np.ndarray, af_chain: str, pitch_ratio: float = 1.0) -> np.ndarray:
    """Studio-grade 64-bit minimum-phase biquad EQ & optional SoX pitch shift via FFmpeg."""
    import subprocess
    import tempfile
    filters = []
    if abs(pitch_ratio - 1.0) > 1e-4:
        filters.append(f"asetrate={int(round(RATE * pitch_ratio))}")
        filters.append(f"aresample={RATE}:filter_size=64:phase_shift=12:cutoff=0.97")
    if af_chain:
        filters.append(af_chain)
    if not filters:
        return x.copy()

    peak = float(np.max(np.abs(x))) + 1e-9
    scale = min(1.0, 0.45 / peak)
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as tf_in, \
         tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as tf_out:
        p_in, p_out = Path(tf_in.name), Path(tf_out.name)
    try:
        pcm_in = np.round(np.clip(x * scale, -1.0, 1.0) * 32767.0).astype(np.int16)
        write_wav_48k_mono_pcm16(p_in, pcm_in.tobytes())
        subprocess.run([
            str(FFMPEG), "-y", "-hide_banner", "-loglevel", "error",
            "-i", str(p_in),
            "-af", ",".join(filters),
            "-ac", "1", "-ar", str(RATE), "-c:a", "pcm_f32le",
            str(p_out),
        ], check=True)
        raw = p_out.read_bytes()
        data_idx = raw.find(b"data")
        data_size = int.from_bytes(raw[data_idx + 4:data_idx + 8], "little")
        y = np.frombuffer(raw[data_idx + 8:data_idx + 8 + data_size], dtype=np.float32).astype(np.float64)
        y = y / scale
    finally:
        p_in.unlink(missing_ok=True)
        p_out.unlink(missing_ok=True)
    return y - np.mean(y)


def _slice_real_shot(src: np.ndarray, t_peak: float, dur: float, pre_ms: float = 3.5) -> np.ndarray:
    """Slice one real gunshot aligned strictly to its crisp leading transient edge."""
    s0 = max(0, int((t_peak - 0.08) * RATE))
    s1 = min(len(src), int((t_peak + dur + 0.15) * RATE))
    seg = src[s0:s1].copy()
    win = seg[:min(len(seg), int(0.18 * RATE))]
    pk_i = int(np.argmax(np.abs(win)))
    pk_v = abs(win[pk_i]) + 1e-9
    onset = pk_i
    while onset > 0 and abs(seg[onset]) > pk_v * 0.04:
        onset -= 1
    onset = max(0, onset - int(pre_ms * 0.001 * RATE))
    out_n = int(round(dur * RATE))
    out = np.zeros(out_n, dtype=np.float64)
    avail = min(out_n, len(seg) - onset)
    if avail > 0:
        out[:avail] = seg[onset:onset + avail]
    fi = min(int(0.002 * RATE), out_n)
    out[:fi] *= np.linspace(0.0, 1.0, fi)
    return out


def _layer_real_valley_echo(
    near_shot: np.ndarray,
    mid_shot: np.ndarray,
    taps: list[tuple[float, float, str]],
    out_dur: float,
) -> np.ndarray:
    """Build authentic outdoor canyon/valley echo strictly from the REAL mid-distance gunshot recording."""
    out_n = int(round(out_dur * RATE))
    mix = np.zeros(out_n, dtype=np.float64)
    n0 = min(len(near_shot), out_n)
    mix[:n0] += near_shot[:n0]

    # Blend subtle real mid-distance body aligned at +4 ms for open-air rifle depth
    mid_norm = mid_shot / (float(np.max(np.abs(mid_shot))) + 1e-9)
    near_pk = float(np.max(np.abs(near_shot))) + 1e-9
    mid_scaled = mid_norm * near_pk
    d0 = int(0.004 * RATE)
    n_mid = min(len(mid_scaled), out_n - d0)
    mix[d0:d0 + n_mid] += 0.32 * mid_scaled[:n_mid]

    # Pre-filtered real outdoor slapback echoes (zero artificial noise/sine!)
    echo_cache: dict[str, np.ndarray] = {}
    for delay_ms, gain, af in taps:
        if af not in echo_cache:
            echo_cache[af] = _ffmpeg_eq(mid_scaled, af)
        src = echo_cache[af]
        d = int(round(delay_ms * 0.001 * RATE))
        if 0 < d < out_n:
            n_copy = min(len(src), out_n - d)
            mix[d:d + n_copy] += gain * src[:n_copy]

    # Smooth natural acoustic decay on final 25% of clip
    k0 = int(out_n * 0.72)
    t_fade = np.linspace(0.0, 1.0, out_n - k0)
    mix[k0:] *= (1.0 - t_fade) ** 1.65

    # Clean warm soft-mastering (zero clipping, preserves crisp real rifle transient!)
    peak = float(np.max(np.abs(mix))) + 1e-9
    mix = np.tanh((mix / peak) * 1.18)
    mix /= float(np.max(np.abs(mix))) + 1e-9
    return (mix * 0.93).astype(np.float32)


def _normalize_clean(x: np.ndarray, peak_target: float = 0.93, fade_out_sec: float = 0.06) -> np.ndarray:
    """Clean peak-normalized float32 clip preserving natural transient dynamics and smooth tail fade."""
    y = x.astype(np.float64).copy()
    fo = min(int(fade_out_sec * RATE), len(y))
    if fo > 4:
        y[-fo:] *= np.linspace(1.0, 0.0, fo)
    fi = min(int(0.002 * RATE), len(y))
    if fi > 2:
        y[:fi] *= np.linspace(0.0, 1.0, fi)
    pk = float(np.max(np.abs(y))) + 1e-9
    return ((y / pk) * peak_target).astype(np.float32)


def build_real_sniper_sfx() -> None:
    """Master user-approved M40A5 (CC0 M24) and SVD (CC0 sharp echoey crack)."""
    m24_raw = _load_real_mono_48k(RAW_AUDIO_DIR / "cc0_m24_sniper_351777.wav")
    svd_raw = _load_real_mono_48k(RAW_AUDIO_DIR / "cc0_svd_echoey_815476.wav")

    # 1. USMC M40A5 (7.62x51mm NATO): user-selected M24 whip-crack + long outdoor tail (#351777, CC0)
    m40_takes = [
        (1.000, ""),
        (0.985, "equalizer=f=320:t=q:w=1.2:g=1.0"),
        (1.016, "equalizer=f=2800:t=q:w=1.4:g=0.9"),
    ]
    for take, (pr, af) in enumerate(m40_takes, 1):
        y = _ffmpeg_eq(m24_raw, af, pitch_ratio=pr) if (af or abs(pr - 1.0) > 1e-4) else m24_raw.copy()
        wav_data = _normalize_clean(y, peak_target=0.93, fade_out_sec=0.08)
        out_path = AUDIO_DIR / f"SW_M40Shot{take:02d}.wav"
        write_wav_48k_mono(out_path, wav_data)
        print(f"SFX_REAL_OK {out_path.name} dur={len(wav_data)/RATE:.2f}s peak={np.max(np.abs(wav_data)):.2f}", flush=True)

    # 2. Taliban SVD Dragunov (7.62x54mmR): user-selected sharp echoey outdoor crack (#815476, CC0)
    svd_takes = [
        (1.000, ""),
        (0.984, "equalizer=f=420:t=q:w=1.2:g=1.0"),
        (1.018, "equalizer=f=2200:t=q:w=1.4:g=0.9"),
    ]
    for take, (pr, af) in enumerate(svd_takes, 1):
        y = _ffmpeg_eq(svd_raw, af, pitch_ratio=pr) if (af or abs(pr - 1.0) > 1e-4) else svd_raw.copy()
        wav_data = _normalize_clean(y, peak_target=0.93, fade_out_sec=0.07)
        out_path = AUDIO_DIR / f"SW_SVDShot{take:02d}.wav"
        write_wav_48k_mono(out_path, wav_data)
        print(f"SFX_REAL_OK {out_path.name} dur={len(wav_data)/RATE:.2f}s peak={np.max(np.abs(wav_data)):.2f}", flush=True)


def write_wav_48k_mono_pcm16(path: Path, pcm16_bytes: bytes, sr: int = RATE) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sr)
        wf.writeframes(pcm16_bytes)


def write_wav_48k_mono(path: Path, samples: np.ndarray, sr: int = RATE) -> None:
    clipped = np.clip(samples, -1.0, 1.0)
    pcm16 = (clipped * 32767.0).astype(np.int16)
    write_wav_48k_mono_pcm16(path, pcm16.tobytes(), sr=sr)


def wav_bytes_to_48k_mono_pcm16(raw_wav: bytes) -> tuple[bytes, float]:
    """Pure-stdlib trim, resample (24->48 kHz), normalize, and fade for Gemini TTS WAV output."""
    with wave.open(io.BytesIO(raw_wav), "rb") as wf:
        src_rate = wf.getframerate()
        nch = wf.getnchannels()
        sw = wf.getsampwidth()
        frames = wf.readframes(wf.getnframes())
    if sw != 2:
        raise RuntimeError(f"Expected 16-bit PCM WAV from Gemini TTS, got sampwidth={sw}")
    raw_i16 = array.array("h")
    raw_i16.frombytes(frames)
    if nch > 1:
        mono = [sum(raw_i16[i:i + nch]) / (nch * 32768.0) for i in range(0, len(raw_i16), nch)]
    else:
        mono = [s / 32768.0 for s in raw_i16]

    # Trim dead silence with 35 ms padding
    first = next((i for i, v in enumerate(mono) if abs(v) > 0.008), 0)
    last = len(mono) - 1 - next((i for i, v in enumerate(reversed(mono)) if abs(v) > 0.008), 0)
    if last > first:
        pad = int(0.035 * src_rate)
        mono = mono[max(0, first - pad):min(len(mono), last + pad + 1)]

    # Linear resample to 48 kHz
    if src_rate != RATE and len(mono) > 1:
        n_out = int(round(len(mono) * RATE / src_rate))
        scale = (len(mono) - 1) / max(1, n_out - 1)
        out = []
        for k in range(n_out):
            pos = k * scale
            i0 = int(pos)
            frac = pos - i0
            i1 = min(i0 + 1, len(mono) - 1)
            out.append(mono[i0] * (1.0 - frac) + mono[i1] * frac)
        mono = out

    peak = max((abs(v) for v in mono), default=0.0)
    gain = (0.84 / peak) if peak > 1e-6 else 1.0
    n = len(mono)
    fade = min(int(0.01 * RATE), n // 4)
    pcm = array.array("h")
    for idx, v in enumerate(mono):
        s = v * gain
        if fade > 1:
            if idx < fade:
                s *= idx / fade
            elif idx >= n - fade:
                s *= (n - 1 - idx) / fade
        pcm.append(max(-32767, min(32767, int(round(s * 32767.0)))))
    return pcm.tobytes(), n / float(RATE)


# =============================================================================
# Gemini 3.8 Flash TTS Voice Design + Dialogue Generation
# =============================================================================

def ensure_sniper_voices(client) -> dict[str, str]:
    profiles = json.loads(PROFILES_FILE.read_text(encoding="utf-8"))
    units = profiles.setdefault("units", {})
    sniper_entry = units.get("us_sniper_team")
    if sniper_entry and sniper_entry.get("voices"):
        voices_cfg = sniper_entry["voices"]
        if all(voices_cfg.get(k, {}).get("voice_id") for k in ("shooter", "spotter")):
            print("REUSING locked us_sniper_team voice_ids from voice_profiles.json", flush=True)
            return {k: voices_cfg[k]["voice_id"] for k in ("shooter", "spotter")}

    # Create newly designed US Sniper Team voices once and lock them immediately
    new_voices = {}
    for role, spec in SNIPER_VOICES_SPEC.items():
        created = client.voices.create(
            store=True,
            voice={
                "model": TTS_MODEL,
                "type": "prompted",
                "display_name": spec["display_name"],
                "gender": spec["gender"],
                "language_code": spec["language_code"],
                "prompted": {"input": spec["prompt"]},
            },
        )
        if not created or not getattr(created, "id", None):
            raise RuntimeError(f"Failed to create Gemini voice for {role}")
        print(f"CREATED_VOICE role={role} voice_id={created.id}", flush=True)
        new_voices[role] = {
            "voice_id": created.id,
            "display_name": spec["display_name"],
            "gender": spec["gender"],
            "language_code": spec["language_code"],
            "prompt": spec["prompt"],
        }

    units["us_sniper_team"] = {
        "provider": "gemini-tts",
        "model": TTS_MODEL,
        "sample_rate": RATE,
        "voices": new_voices,
        "notes": "Dedicated quiet USMC Scout Sniper (shooter + spotter) hide dialogue SW_SniperCall01..10 & SW_SniperReply01..10. Never call voices.create() when adding lines.",
    }
    PROFILES_FILE.write_text(json.dumps(profiles, indent=2) + "\n", encoding="utf-8")
    print(f"LOCKED us_sniper_team voices into {PROFILES_FILE}", flush=True)
    return {k: new_voices[k]["voice_id"] for k in ("shooter", "spotter")}


def synthesize_tts_line(client, voice_id: str, text: str, style: str) -> tuple[bytes, float]:
    import time
    import urllib.error
    import urllib.request

    api_key = os.environ["GEMINI_API_KEY"]
    url = "https://generativelanguage.googleapis.com/v1beta/interactions"
    payload = json.dumps({
        "model": TTS_MODEL,
        "input": [{
            "type": "user_input",
            "content": [{
                "type": "text",
                "text": text,
                "annotations": [{
                    "type": "speech_metadata",
                    "style": style,
                }],
            }],
        }],
        "response_format": {"type": "audio"},
        "generation_config": {
            "speech_config": [{"voice": voice_id}],
        },
    }).encode("utf-8")

    last_exc: Exception | None = None
    for attempt in range(1, 5):
        req = urllib.request.Request(
            url,
            data=payload,
            headers={
                "x-goog-api-key": api_key,
                "Content-Type": "application/json",
            },
            method="POST",
        )
        try:
            with urllib.request.urlopen(req, timeout=35) as resp:
                body = json.loads(resp.read().decode("utf-8"))
            audio_b64 = None
            for step in body.get("steps", []):
                if step.get("type") == "model_output":
                    for item in step.get("content", []):
                        if item.get("type") == "audio" and item.get("data"):
                            audio_b64 = item["data"]
            if not audio_b64:
                for out in body.get("outputs", []):
                    if out.get("type") == "audio" and out.get("data"):
                        audio_b64 = out["data"]
            if not audio_b64:
                raise RuntimeError(f"No audio payload in response keys={list(body.keys())}")
            raw_wav = base64.b64decode(audio_b64)
            return wav_bytes_to_48k_mono_pcm16(raw_wav)
        except urllib.error.HTTPError as exc:
            err_body = exc.read().decode("utf-8", errors="replace")[:300]
            last_exc = RuntimeError(f"HTTP {exc.code}: {err_body}")
            print(f"TTS_HTTP_RETRY attempt={attempt} code={exc.code} body={err_body}", flush=True)
            time.sleep(8.0 if exc.code == 429 else 2.5 * attempt)
        except Exception as exc:
            last_exc = exc
            print(f"TTS_RETRY attempt={attempt} err={exc}", flush=True)
            time.sleep(3.0 * attempt)
    raise RuntimeError(f"TTS failed after retries for text={text!r}: {last_exc}")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--sfx-only", action="store_true")
    parser.add_argument("--voices-only", action="store_true")
    parser.add_argument("--only-missing", action="store_true")
    args = parser.parse_args()

    AUDIO_DIR.mkdir(parents=True, exist_ok=True)
    REVIEW_DIR.mkdir(parents=True, exist_ok=True)

    if not args.voices_only:
        build_real_sniper_sfx()

    if not args.sfx_only:
        if not os.environ.get("GEMINI_API_KEY"):
            raise RuntimeError("GEMINI_API_KEY is not set; cannot generate US Sniper Team voices.")
        profiles = json.loads(PROFILES_FILE.read_text(encoding="utf-8"))
        sniper_voices = profiles.get("units", {}).get("us_sniper_team", {}).get("voices", {})
        if not all(sniper_voices.get(k, {}).get("voice_id") for k in ("shooter", "spotter")):
            raise RuntimeError("Locked us_sniper_team voice_ids missing from voice_profiles.json; refusing to call voices.create().")
        voice_ids = {k: sniper_voices[k]["voice_id"] for k in ("shooter", "spotter")}
        print("REUSING locked us_sniper_team voice_ids from voice_profiles.json", flush=True)

        for pair_num, call_role, call_style, call_text, reply_role, reply_style, reply_text in SNIPER_DIALOGUE:
            call_path = AUDIO_DIR / f"SW_SniperCall{pair_num:02d}.wav"
            if not (args.only_missing and call_path.is_file()):
                pcm_bytes, dur = synthesize_tts_line(None, voice_ids[call_role], call_text, call_style)
                write_wav_48k_mono_pcm16(call_path, pcm_bytes)
                print(f"VOICE_OK {call_path.name} ({call_role}) dur={dur:.2f}s", flush=True)

            reply_path = AUDIO_DIR / f"SW_SniperReply{pair_num:02d}.wav"
            if not (args.only_missing and reply_path.is_file()):
                pcm_bytes, dur = synthesize_tts_line(None, voice_ids[reply_role], reply_text, reply_style)
                write_wav_48k_mono_pcm16(reply_path, pcm_bytes)
                print(f"VOICE_OK {reply_path.name} ({reply_role}) dur={dur:.2f}s", flush=True)


if __name__ == "__main__":
    main()

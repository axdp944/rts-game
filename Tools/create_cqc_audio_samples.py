"""Generate standalone CQC hand-to-hand audio samples (4 voices + 6 fight SFX) for audition.

Saves 48 kHz 16-bit mono PCM WAV files into AudioSamples/CQC/ without integrating into Unreal.

Run with:
  Intermediate/RiverfrontMortarSound/env/Scripts/python.exe Tools/create_cqc_audio_samples.py
"""

from __future__ import annotations

from pathlib import Path
import numpy as np
import soundfile as sf
import torch
from qwen_tts import Qwen3TTSModel

ROOT = Path(__file__).resolve().parents[1]
OUT_DIR = ROOT / "AudioSamples" / "CQC"
MODEL = "Qwen/Qwen3-TTS-12Hz-1.7B-VoiceDesign"
SR = 48_000


VOICE_US_1 = (
    "26-year-old American male US Army infantryman with a raw, strained, raspy voice "
    "screaming furiously while wrestling in brutal close-quarters hand-to-hand combat. "
    "Desperate, ferocious, breathless shouting outdoors with vocal grit and anger. "
    "Dry close speech only: no music, no echo, no radio static, no sound effects."
)

VOICE_US_2 = (
    "30-year-old American male US Marine sergeant with a deep, gravelly, aggressive voice "
    "shouting at full volume as he rushes in to save a downed teammate in close combat. "
    "High-adrenaline, clipped, furious battlefield bark. Dry close speech only: no music, "
    "no studio reverb, no static, no sound effects."
)

VOICE_TALIBAN_1 = (
    "34-year-old Afghan Pashtun male insurgent fighter with a harsh, weathered, guttural "
    "baritone voice and a strong Pashto-Afghan accent, yelling fiercely outdoors during a "
    "close-range assault. Raw, intense, raspy battlefield shouting. Dry close speech only: "
    "no music, no echo, no radio static, no sound effects."
)

VOICE_TALIBAN_2 = (
    "25-year-old Afghan male Taliban fighter with a rough, frantic, high-intensity voice "
    "and a distinct Afghan accent, snarling and screaming in a brutal hand-to-hand grapple. "
    "Breathless, strained, aggressive combat yell. Dry close speech only: no music, "
    "no reverb, no static, no sound effects."
)

VOICE_LINES = [
    ("US_Infantry_01_HandToHand", "Get off me, motherfucker! Drop that knife!", VOICE_US_1, 4101),
    ("US_Infantry_02_RescueShout", "Hang on! Get off him, motherfucker! Stay down!", VOICE_US_2, 4102),
    ("Taliban_01_AssaultYell", "Allahu Akbar! Kill the infidel! Take him down!", VOICE_TALIBAN_1, 4201),
    ("Taliban_02_CloseCombatScream", "Die, American dog! Grab his rifle! Aargh!", VOICE_TALIBAN_2, 4202),
]


def resample_linear(audio: np.ndarray, src_rate: int, dst_rate: int) -> np.ndarray:
    if src_rate == dst_rate or len(audio) == 0:
        return audio
    n_out = int(round(len(audio) * dst_rate / src_rate))
    x_old = np.linspace(0.0, 1.0, len(audio), endpoint=False)
    x_new = np.linspace(0.0, 1.0, n_out, endpoint=False)
    return np.interp(x_new, x_old, audio).astype(np.float32)


def trim_silence(audio: np.ndarray, rate: int, thresh: float = 0.012) -> np.ndarray:
    idx = np.where(np.abs(audio) > thresh)[0]
    if len(idx) == 0:
        return audio
    pad = int(0.04 * rate)
    start = max(0, int(idx[0]) - pad)
    end = min(len(audio), int(idx[-1]) + pad)
    trimmed = audio[start:end].copy()
    fade = min(int(0.01 * rate), len(trimmed) // 4)
    if fade > 1:
        ramp = np.linspace(0.0, 1.0, fade, dtype=np.float32)
        trimmed[:fade] *= ramp
        trimmed[-fade:] *= ramp[::-1]
    return trimmed


def bandpass_fft(x: np.ndarray, lo_hz: float, hi_hz: float, sr: int = SR) -> np.ndarray:
    freqs = np.fft.rfftfreq(len(x), d=1.0 / sr)
    spec = np.fft.rfft(x)
    mask = (freqs >= lo_hz) & (freqs <= hi_hz)
    # Soft rolloff edges
    edge = np.zeros_like(freqs, dtype=np.float32)
    edge[mask] = 1.0
    return np.fft.irfft(spec * edge, n=len(x)).astype(np.float32)


def normalize_peak(x: np.ndarray, target: float = 0.90) -> np.ndarray:
    peak = float(np.max(np.abs(x))) if len(x) else 0.0
    if peak > 1e-6:
        x = x * (target / peak)
    return np.tanh(x * 1.15).astype(np.float32) * (target / np.tanh(1.15))


def make_sfx_buttstock_smash() -> np.ndarray:
    """Heavy rifle buttstock swing + skull/helmet crack + low-end bone thud."""
    rng = np.random.default_rng(701)
    dur = 0.95
    t = np.linspace(0.0, dur, int(SR * dur), endpoint=False, dtype=np.float32)
    out = np.zeros_like(t)

    # 0.00 - 0.16s: heavy rifle swing whoosh
    whoosh_env = np.exp(-((t - 0.10) / 0.055) ** 2)
    whoosh = bandpass_fft(rng.standard_normal(len(t)), 220, 1100) * whoosh_env * 0.45
    out += whoosh

    # 0.16s: brutal impact (sub-bass thud + wood/polymer rifle stock knock + bone crack)
    t_imp = np.maximum(0.0, t - 0.16)
    mask = (t >= 0.16).astype(np.float32)
    sub_freq = 145.0 * np.exp(-t_imp * 18.0) + 42.0
    sub_phase = 2.0 * np.pi * np.cumsum(sub_freq) / SR
    thud = np.sin(sub_phase) * np.exp(-t_imp * 13.5) * mask * 1.15

    # Polymer/wood rifle stock resonance (320 Hz + 680 Hz)
    stock = (np.sin(2 * np.pi * 310 * t_imp) * 0.55 + np.sin(2 * np.pi * 690 * t_imp) * 0.30) * np.exp(-t_imp * 34.0) * mask

    # Sharp dry skull/bone crack transient
    crack_n = bandpass_fft(rng.standard_normal(len(t)), 900, 5200)
    crack = crack_n * (np.exp(-t_imp * 65.0) + 0.45 * np.exp(-np.maximum(0.0, t - 0.185) * 80.0) * (t >= 0.185)) * mask * 1.4

    # Slight gear/sling clatter tail
    clatter = bandpass_fft(rng.standard_normal(len(t)), 1800, 6500) * np.exp(-np.maximum(0.0, t - 0.24) * 9.0) * (t >= 0.24) * 0.16
    out += thud + stock + crack + clatter
    return normalize_peak(out, 0.92)


def make_sfx_kbar_slash_stab() -> np.ndarray:
    """Metallic KA-BAR blade unsheathe/slice followed by visceral stab impact."""
    rng = np.random.default_rng(702)
    dur = 1.05
    t = np.linspace(0.0, dur, int(SR * dur), endpoint=False, dtype=np.float32)
    out = np.zeros_like(t)

    # 0.02 - 0.24s: metallic blade ring & fast air slice
    t_s = np.maximum(0.0, t - 0.02)
    m_s = (t >= 0.02).astype(np.float32)
    blade_ring = (
        np.sin(2 * np.pi * 3180 * t_s) * 0.35
        + np.sin(2 * np.pi * 4820 * t_s) * 0.25
        + np.sin(2 * np.pi * 6450 * t_s) * 0.15
    ) * np.exp(-t_s * 14.0) * m_s * 0.42
    slice_air = bandpass_fft(rng.standard_normal(len(t)), 1600, 7500) * np.exp(-((t - 0.17) / 0.045) ** 2) * 0.65
    out += blade_ring + slice_air

    # 0.26s: brutal deep stab punch + wet rip
    t_i = np.maximum(0.0, t - 0.26)
    m_i = (t >= 0.26).astype(np.float32)
    body_thump = np.sin(2 * np.pi * (95 * np.exp(-t_i * 15) + 38) * t_i) * np.exp(-t_i * 18.0) * m_i * 0.95
    flesh_rip = bandpass_fft(rng.standard_normal(len(t)), 450, 2800) * (np.exp(-t_i * 22.0) + 0.5 * np.exp(-np.maximum(0.0, t - 0.34) * 18.0) * (t >= 0.34)) * m_i * 1.15
    steel_zing = np.sin(2 * np.pi * 4120 * t_i) * np.exp(-t_i * 26.0) * m_i * 0.22
    out += body_thump + flesh_rip + steel_zing
    return normalize_peak(out, 0.90)


def make_sfx_brass_knuckle_punch() -> np.ndarray:
    """Fast fist swing + metallic-brass jaw crunch + heavy impact."""
    rng = np.random.default_rng(703)
    dur = 0.80
    t = np.linspace(0.0, dur, int(SR * dur), endpoint=False, dtype=np.float32)
    out = np.zeros_like(t)

    # Fast fist whoosh
    whoosh = bandpass_fft(rng.standard_normal(len(t)), 300, 1600) * np.exp(-((t - 0.08) / 0.032) ** 2) * 0.50
    out += whoosh

    # 0.12s: brass-on-jaw crack
    t_i = np.maximum(0.0, t - 0.12)
    m_i = (t >= 0.12).astype(np.float32)
    punch_sub = np.sin(2 * np.pi * np.cumsum((175 * np.exp(-t_i * 22) + 46) / SR)) * np.exp(-t_i * 16.0) * m_i * 1.15
    brass_clink = (np.sin(2 * np.pi * 2420 * t_i) * 0.4 + np.sin(2 * np.pi * 3890 * t_i) * 0.25) * np.exp(-t_i * 55.0) * m_i * 0.55
    jaw_crunch = bandpass_fft(rng.standard_normal(len(t)), 1100, 5600) * np.exp(-t_i * 42.0) * m_i * 1.35
    out += punch_sub + brass_clink + jaw_crunch
    return normalize_peak(out, 0.92)


def make_sfx_bayonet_thrust() -> np.ndarray:
    """Rifle lunge + metallic bayonet ring + heavy torso thrust."""
    rng = np.random.default_rng(704)
    dur = 0.95
    t = np.linspace(0.0, dur, int(SR * dur), endpoint=False, dtype=np.float32)
    out = np.zeros_like(t)

    # Lunge forward air + gear rush
    rush = bandpass_fft(rng.standard_normal(len(t)), 350, 2400) * np.exp(-((t - 0.13) / 0.06) ** 2) * 0.50
    out += rush

    # 0.19s: heavy steel-on-gear/torso thrust
    t_i = np.maximum(0.0, t - 0.19)
    m_i = (t >= 0.19).astype(np.float32)
    lug_clank = (np.sin(2 * np.pi * 1950 * t_i) * 0.45 + np.sin(2 * np.pi * 3560 * t_i) * 0.35) * np.exp(-t_i * 22.0) * m_i * 0.55
    impact = np.sin(2 * np.pi * np.cumsum((125 * np.exp(-t_i * 16) + 44) / SR)) * np.exp(-t_i * 14.0) * m_i * 1.05
    rip = bandpass_fft(rng.standard_normal(len(t)), 600, 3800) * np.exp(-t_i * 25.0) * m_i * 1.15
    # Pull-out scrape at 0.46s
    t_p = np.maximum(0.0, t - 0.46)
    m_p = (t >= 0.46).astype(np.float32)
    pull = bandpass_fft(rng.standard_normal(len(t)), 900, 4200) * np.exp(-t_p * 18.0) * m_p * 0.55
    out += lug_clank + impact + rip + pull
    return normalize_peak(out, 0.90)


def make_sfx_ground_tackle_grapple() -> np.ndarray:
    """Heavy body slam onto gravel/dirt + tactical rig thump + wrestling scuffle."""
    rng = np.random.default_rng(705)
    dur = 1.45
    t = np.linspace(0.0, dur, int(SR * dur), endpoint=False, dtype=np.float32)
    out = np.zeros_like(t)

    # 0.08s: massive two-body dirt slam
    t1 = np.maximum(0.0, t - 0.08)
    m1 = (t >= 0.08).astype(np.float32)
    slam = np.sin(2 * np.pi * np.cumsum((110 * np.exp(-t1 * 14) + 32) / SR)) * np.exp(-t1 * 10.5) * m1 * 1.25
    dirt_spray = bandpass_fft(rng.standard_normal(len(t)), 250, 2600) * np.exp(-t1 * 9.5) * m1 * 0.90
    gear_thud = bandpass_fft(rng.standard_normal(len(t)), 1400, 5000) * np.exp(-t1 * 24.0) * m1 * 0.45
    out += slam + dirt_spray + gear_thud

    # 0.45s & 0.85s: grappling scuffle + knee/elbow dirt scrapes
    for onset, amp in [(0.42, 0.55), (0.76, 0.48), (1.02, 0.35)]:
        ts = np.maximum(0.0, t - onset)
        ms = (t >= onset).astype(np.float32)
        scuffle = bandpass_fft(rng.standard_normal(len(t)), 280, 2200) * np.exp(-ts * 11.0) * ms * amp
        thump = np.sin(2 * np.pi * 62 * ts) * np.exp(-ts * 18.0) * ms * (amp * 0.65)
        out += scuffle + thump

    return normalize_peak(out, 0.90)


def make_sfx_m9_sidearm_pointblank() -> np.ndarray:
    """Sharp point-blank 9mm M9 Beretta crack + slide snap + distant brass casing clink."""
    rng = np.random.default_rng(706)
    dur = 1.25
    t = np.linspace(0.0, dur, int(SR * dur), endpoint=False, dtype=np.float32)
    out = np.zeros_like(t)

    # 0.02s: sharp supersonic 9mm muzzle crack + punchy low-mid blast
    t0 = np.maximum(0.0, t - 0.02)
    m0 = (t >= 0.02).astype(np.float32)
    crack = bandpass_fft(rng.standard_normal(len(t)), 600, 12000) * np.exp(-t0 * 52.0) * m0 * 2.2
    blast = np.sin(2 * np.pi * np.cumsum((240 * np.exp(-t0 * 28) + 58) / SR)) * np.exp(-t0 * 22.0) * m0 * 1.15
    tail = bandpass_fft(rng.standard_normal(len(t)), 180, 2400) * np.exp(-t0 * 6.5) * m0 * 0.42

    # 0.075s: metallic M9 slide cycle clack
    tsl = np.maximum(0.0, t - 0.075)
    msl = (t >= 0.075).astype(np.float32)
    slide = (np.sin(2 * np.pi * 2850 * tsl) + 0.6 * np.sin(2 * np.pi * 4620 * tsl)) * np.exp(-tsl * 65.0) * msl * 0.35

    # 0.56s & 0.68s: 9mm brass casing bouncing on gravel/hard ground
    for bounce_t, amp in [(0.56, 0.22), (0.68, 0.13), (0.76, 0.07)]:
        tb = np.maximum(0.0, t - bounce_t)
        mb = (t >= bounce_t).astype(np.float32)
        brass = (np.sin(2 * np.pi * 6840 * tb) + 0.7 * np.sin(2 * np.pi * 9210 * tb)) * np.exp(-tb * 48.0) * mb * amp
        out += brass

    out += crack + blast + tail + slide
    return normalize_peak(out, 0.94)


def main() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)

    # 1) Generate the 6 close-combat fight SFX first (fast, deterministic)
    sfx_items = [
        ("SFX_01_RifleButtstockSmash", make_sfx_buttstock_smash()),
        ("SFX_02_KBarKnifeSlashStab", make_sfx_kbar_slash_stab()),
        ("SFX_03_BrassKnucklePunch", make_sfx_brass_knuckle_punch()),
        ("SFX_04_BayonetThrust", make_sfx_bayonet_thrust()),
        ("SFX_05_GroundTackleGrapple", make_sfx_ground_tackle_grapple()),
        ("SFX_06_M9SidearmPointBlank", make_sfx_m9_sidearm_pointblank()),
    ]
    for name, wav in sfx_items:
        p = OUT_DIR / f"{name}.wav"
        sf.write(p, wav, SR, subtype="PCM_16")
        print(f"Generated {p.name} ({len(wav) / SR:.2f}s)", flush=True)

    # 2) Generate the 4 voice samples via Qwen3-TTS VoiceDesign (2 US infantry, 2 Taliban)
    device = "cuda:0" if torch.cuda.is_available() else "cpu"
    dtype = torch.float16 if device.startswith("cuda") else torch.float32
    print(f"Loading {MODEL} on {device} ({dtype})...", flush=True)
    model = Qwen3TTSModel.from_pretrained(
        MODEL, device_map=device, dtype=dtype, attn_implementation="sdpa"
    )
    for name, text, instruct, seed in VOICE_LINES:
        torch.manual_seed(seed)
        if torch.cuda.is_available():
            torch.cuda.manual_seed_all(seed)
        waves, rate = model.generate_voice_design(
            text=text, language="English", instruct=instruct, max_new_tokens=140
        )
        audio = np.asarray(waves[0], dtype=np.float32)
        audio = trim_silence(audio, rate)
        audio = resample_linear(audio, rate, SR)
        peak = float(np.max(np.abs(audio))) if len(audio) else 0.0
        if peak > 0.0:
            audio *= min(0.90 / peak, 1.0)
        p = OUT_DIR / f"{name}.wav"
        sf.write(p, audio, SR, subtype="PCM_16")
        print(f"Generated {p.name} ({len(audio) / SR:.2f}s): {text}", flush=True)

    print("All 10 CQC audio samples generated in AudioSamples/CQC/", flush=True)


if __name__ == "__main__":
    main()

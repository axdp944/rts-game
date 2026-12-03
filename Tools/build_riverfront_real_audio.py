"""Master real-recorded 48 kHz combat gunfire & explosion audio banks for Riverfront.

Replaces synthetic/short rifle, MG, 40mm, RPG, and AT-4 audio with genuine verified
Public Domain (US DoD / USMC / US Army), CC0 (Free Firearm Sound Library / OpenGameArt),
and CC BY 3.0 (Wikimedia Commons) recordings, balanced to match the real DShK benchmark.

Outputs 48 kHz 16-bit mono PCM WAVs into:
  - Tools/RiverfrontAudio/            (canonical game source assets imported into UE)
  - ReferenceArchive/Riverfront/Shared-weapon-audio/audio-reviews/  (audition showcase WAV)
"""

import math
import struct
import wave
from pathlib import Path

import numpy as np


ROOT = Path(__file__).resolve().parents[1]
RAW_DIR = ROOT / "Intermediate/RiverfrontSources/AudioRaw"
TRACKS_DIR = RAW_DIR / "tracks"
FIREARM_LIB = RAW_DIR / "FirearmLib/Prepared SFX Library"
OUT_AUDIO = ROOT / "Tools/RiverfrontAudio"
REVIEW_DIR = ROOT / "ReferenceArchive/Riverfront/Shared-weapon-audio/audio-reviews"
RATE = 48_000


def load_wav_mono(path: Path) -> np.ndarray:
    """Load 16/24/32-bit mono or stereo WAV and FFT-resample cleanly to 48 kHz float64 mono."""
    with wave.open(str(path), "rb") as w:
        nch = w.getnchannels()
        sw = w.getsampwidth()
        sr = w.getframerate()
        nf = w.getnframes()
        raw = w.readframes(nf)
    if sw == 2:
        x = np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0
    elif sw == 3:
        b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3)
        v = b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16)
        v = np.where(v >= 0x800000, v - 0x1000000, v)
        x = v.astype(np.float64) / 8388608.0
    elif sw == 4:
        x = np.frombuffer(raw, dtype=np.int32).astype(np.float64) / 2147483648.0
    else:
        raise ValueError(f"Unsupported sample width {sw} in {path}")
    if nch > 1:
        x = x.reshape(-1, nch).mean(axis=1)
    if sr != RATE:
        # Clean anti-aliased FFT resample (preserves sharp gun transient up to 22 kHz!)
        n_out = max(1, int(round(len(x) * RATE / sr)))
        spec = np.fft.rfft(x)
        n_half = n_out // 2 + 1
        out_spec = np.zeros(n_half, dtype=np.complex128)
        copy_n = min(len(spec), n_half)
        out_spec[:copy_n] = spec[:copy_n]
        x = np.fft.irfft(out_spec, n=n_out) * (n_out / len(x))
    return x - np.mean(x)


def fft_eq(x: np.ndarray, bands) -> np.ndarray:
    """Zero-phase FFT equalizer: bands = list of (freq_hz, gain_db) control points (sorted)."""
    n = len(x)
    spec = np.fft.rfft(x)
    freqs = np.fft.rfftfreq(n, 1.0 / RATE)
    f_pts = np.array([b[0] for b in bands], dtype=np.float64)
    g_pts = np.array([10.0 ** (b[1] / 20.0) for b in bands], dtype=np.float64)
    gain = np.interp(freqs, f_pts, g_pts)
    return np.fft.irfft(spec * gain, n=n)


def pitch_shift_resample(x: np.ndarray, ratio: float) -> np.ndarray:
    """Simple speed/pitch variation (ratio < 1 = deeper/heavier, ratio > 1 = snappier)."""
    if abs(ratio - 1.0) < 1e-4:
        return x.copy()
    n_out = max(1, int(round(len(x) / ratio)))
    idx = np.linspace(0.0, len(x) - 1.0, n_out)
    return np.interp(idx, np.arange(len(x)), x)


def trim_onset(x: np.ndarray, t_start: float, dur: float, pre_ms: float = 4.0) -> np.ndarray:
    """Slice window around t_start and align cleanly to exact sharp leading attack edge."""
    s0 = max(0, int((t_start - 0.08) * RATE))
    s1 = min(len(x), int((t_start + dur + 0.15) * RATE))
    seg = x[s0:s1].copy()
    # Find peak in first 0.25s and backtrack to 6% of peak for razor-sharp zero-latency firing!
    search = seg[:min(len(seg), int(0.30 * RATE))]
    pk_i = int(np.argmax(np.abs(search)))
    pk_v = abs(search[pk_i]) + 1e-9
    onset = pk_i
    while onset > 0 and abs(seg[onset]) > pk_v * 0.06:
        onset -= 1
    onset = max(0, onset - int(pre_ms * 0.001 * RATE))
    out_n = int(round(dur * RATE))
    out = np.zeros(out_n, dtype=np.float64)
    avail = min(out_n, len(seg) - onset)
    if avail > 0:
        out[:avail] = seg[onset:onset + avail]
    # 2ms clickless fade-in
    fi = min(int(0.002 * RATE), out_n)
    out[:fi] *= np.linspace(0.0, 1.0, fi)
    return out


def apply_outdoor_tail_fade(x: np.ndarray, tail_start_frac: float = 0.62, fade_power: float = 1.6) -> np.ndarray:
    """Smooth natural acoustic decay to absolute silence on the last portion of the clip."""
    y = x.copy()
    n = len(y)
    k0 = int(n * tail_start_frac)
    if k0 < n:
        t = np.linspace(0.0, 1.0, n - k0)
        y[k0:] *= (1.0 - t) ** fade_power
    return y


def soft_master(x: np.ndarray, drive: float = 1.25, target_peak: float = 0.93,
                target_rms: float = None, active_sec: float = 0.35) -> np.ndarray:
    """Natural-dynamics punchy mastering matching the DShK benchmark (preserves sharp crest factor!)."""
    y = x - np.mean(x)
    pk = np.max(np.abs(y)) + 1e-9
    y = y / pk
    if target_rms is not None:
        n_act = min(len(y), max(1, int(active_sec * RATE)))
        cur_rms = math.sqrt(float(np.mean(y[:n_act] ** 2))) + 1e-9
        ratio = target_rms / cur_rms
        d = max(1.05, min(2.2, drive * max(0.85, min(1.85, ratio * 0.85))))
        y = np.tanh(y * d) / math.tanh(d)
    else:
        y = np.tanh(y * drive) / math.tanh(drive)
    y = y * (target_peak / (np.max(np.abs(y)) + 1e-9))
    fi = min(96, len(y))
    fo = min(int(0.03 * RATE), len(y))
    y[:fi] *= np.linspace(0.0, 1.0, fi)
    y[-fo:] *= np.linspace(1.0, 0.0, fo)
    return y


def mix_add(buf: np.ndarray, layer: np.ndarray, offset_sec: float, gain: float = 1.0) -> None:
    s0 = int(round(offset_sec * RATE))
    if s0 >= len(buf):
        return
    n = min(len(layer), len(buf) - s0)
    if n > 0:
        buf[s0:s0 + n] += layer[:n] * gain


def save_wav(path: Path, samples: np.ndarray) -> tuple:
    path.parent.mkdir(parents=True, exist_ok=True)
    clipped = np.clip(samples, -1.0, 1.0)
    pcm = np.round(clipped * 32767.0).astype(np.int16)
    with wave.open(str(path), "wb") as w:
        w.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        w.writeframes(pcm.tobytes())
    dur = len(clipped) / RATE
    pk = float(np.max(np.abs(clipped)))
    rms = float(np.sqrt(np.mean(clipped * clipped)))
    print(f"  MASTERED {path.name:28s} dur={dur:5.2f}s  peak={pk:.3f}  rms={rms:.3f}")
    return dur, pk, rms


def main():
    OUT_AUDIO.mkdir(parents=True, exist_ok=True)
    REVIEW_DIR.mkdir(parents=True, exist_ok=True)

    print("=== LOADING VERIFIED REAL RECORDINGS ===")
    # CC0 96 kHz / 24-bit Free Firearm Sound Library
    ar_24 = load_wav_mono(FIREARM_LIB / "AR-15/D_24P.wav")
    ar_32 = load_wav_mono(FIREARM_LIB / "AR-15/D_32P.wav")
    ak_28 = load_wav_mono(FIREARM_LIB / "AK-47/C_28P.wav")
    ak_29 = load_wav_mono(FIREARM_LIB / "AK-47/C_29P.wav")
    mosin_21 = load_wav_mono(FIREARM_LIB / "Mosin Nagant/M_21P.wav")
    mosin_26 = load_wav_mono(FIREARM_LIB / "Mosin Nagant/M_26P.wav")

    # Verified Public Domain US DoD / USMC / US Army & CC BY 3.0 live-fire recordings
    saw_live = load_wav_mono(TRACKS_DIR / "us_saw_morocco.wav")
    pkm_live = load_wav_mono(TRACKS_DIR / "ccby_pkm_meltdown.wav")
    m32_40mm = load_wav_mono(TRACKS_DIR / "usmc_m32_40mm.wav")
    mk19_40mm = load_wav_mono(TRACKS_DIR / "ccby_mk19_40mm.wav")
    rpg_live = load_wav_mono(TRACKS_DIR / "usmc_rpg_live.wav")
    at4_live = load_wav_mono(TRACKS_DIR / "us_at4_firing.wav")

    # Verified Public Domain / CC0 / CC BY 3.0 explosions & supersonic pressure shockwaves
    pd_exp10 = load_wav_mono(TRACKS_DIR / "pd_explosion_10.wav")
    pd_expls = load_wav_mono(TRACKS_DIR / "pd_explosion_ls100155.wav")
    sonic_boom = load_wav_mono(TRACKS_DIR / "ccby_sonic_boom.wav")
    oga_exp = load_wav_mono(TRACKS_DIR / "oga_cc0_explosion.wav")
    oga_chunky = load_wav_mono(TRACKS_DIR / "oga_cc0_chunky_explosion.wav")

    # Extract clean real outdoor rifle tail impulses for subtle realistic outdoor valley extension
    ar_tail_ref = trim_onset(ar_24, 0.59, 1.35)
    mosin_shots = [
        trim_onset(mosin_21, 1.04, 1.35),
        trim_onset(mosin_21, 5.03, 1.35),
        trim_onset(mosin_26, 1.15, 1.35),
        trim_onset(mosin_26, 6.12, 1.35),
    ]

    audition_segments = []

    def record_audition(label, wav_data):
        audition_segments.append((label, wav_data.copy()))

    # ------------------------------------------------------------------
    # 1. US M4A1 / M16A1 (5.56 mm NATO) — 4 real 96kHz/24-bit CC0 shots!
    # ------------------------------------------------------------------
    print("\n=== 1. US M4A1 / M16A1 (5.56 mm) ===")
    m4_sources = [
        (ar_24, 0.59, 1.28, 1.00),
        (ar_24, 3.94, 1.28, 1.02),
        (ar_32, 0.71, 1.32, 0.98),
        (ar_32, 5.65, 1.32, 1.01),
    ]
    m4_eq = [(0, -18), (55, -2), (160, +3.2), (380, +2.0), (1400, +0.5), (3800, +2.2), (9000, +1.5), (20000, -1)]
    m4_masters = []
    for idx, (src, ts, dur, pr) in enumerate(m4_sources, 1):
        clip = trim_onset(src, ts, dur)
        clip = pitch_shift_resample(clip, pr)[:int(dur * RATE)]
        clip = fft_eq(clip, m4_eq)
        clip = apply_outdoor_tail_fade(clip, 0.65, 1.5)
        clip = soft_master(clip, drive=1.55, target_peak=0.92, target_rms=0.145)
        save_wav(OUT_AUDIO / f"SW_M4Shot{idx:02d}.wav", clip)
        m4_masters.append(clip)
    # Replace fallback SW_RifleShot too so zero synth rifle audio exists anywhere!
    save_wav(OUT_AUDIO / "SW_RifleShot.wav", m4_masters[0])
    record_audition("US_M4A1_556", m4_masters[0])

    # ------------------------------------------------------------------
    # 2. OPFOR AK-47 / AKM (7.62x39 mm) — 4 real 96kHz/24-bit CC0 shots!
    # ------------------------------------------------------------------
    print("\n=== 2. OPFOR AK-47 / AKM (7.62x39 mm) ===")
    ak_sources = [
        (ak_28, 0.62, 1.38, 0.97),
        (ak_28, 3.26, 1.38, 1.00),
        (ak_28, 6.03, 1.38, 0.95),
        (ak_28, 9.16, 1.38, 0.99),
    ]
    # Heavy 7.62x39 bark: deeper chest thump (110-280 Hz) + throaty mid bite (650-1600 Hz)
    ak_eq = [(0, -14), (45, 0), (130, +4.2), (280, +2.8), (950, +1.8), (2800, +1.0), (8000, -0.5), (20000, -3)]
    ak_masters = []
    for idx, (src, ts, dur, pr) in enumerate(ak_sources, 1):
        clip = trim_onset(src, ts, dur)
        clip = pitch_shift_resample(clip, pr)[:int(dur * RATE)]
        clip = fft_eq(clip, ak_eq)
        clip = apply_outdoor_tail_fade(clip, 0.66, 1.5)
        clip = soft_master(clip, drive=1.65, target_peak=0.93, target_rms=0.158)
        save_wav(OUT_AUDIO / f"SW_AKShot{idx:02d}.wav", clip)
        ak_masters.append(clip)
    record_audition("OPFOR_AK47_762x39", ak_masters[0])

    # ------------------------------------------------------------------
    # 3. US M249 SAW (5.56 mm, ~800 RPM) — Real US DoD SAW bursts + crisp 5.56 punch & outdoor tail!
    # ------------------------------------------------------------------
    print("\n=== 3. US M249 SAW (5.56 mm, 800 RPM) ===")
    # Extract clean real M249 bursts from us_saw_morocco.wav (visually verified bipod M249 live fire!)
    # Plus reinforce each round's supersonic crack slightly with real 96kHz 5.56mm AR-15 impulse so
    # camera-mic AGC compression never dulls the sharp outdoor snap!
    saw_specs = [
        ("SW_AutomaticRollShort.wav", 26.24, 4, 0.074, 1.25),
        ("SW_AutomaticRoll.wav",      30.15, 6, 0.077, 1.44),
        ("SW_AutomaticRollLong.wav",  35.10, 8, 0.075, 1.62),
    ]
    saw_eq = [(0, -24), (70, -4), (165, +3.5), (420, +2.2), (1600, +1.2), (4500, +2.4), (10000, +1.0), (20000, -2)]
    saw_masters = []
    for fname, ts, n_rounds, dt, dur in saw_specs:
        # Base authentic M249 live belt burst & range acoustics
        live_burst = trim_onset(saw_live, ts, dur)
        # Keep only the active burst + quick fade on live track so no stray later range shouts enter the tail
        burst_end = min(dur - 0.15, n_rounds * dt + 0.18)
        mask = np.ones(len(live_burst))
        m0 = int(burst_end * RATE)
        m1 = min(len(live_burst), int((burst_end + 0.45) * RATE))
        if m1 > m0:
            mask[m0:m1] = np.linspace(1.0, 0.0, m1 - m0) ** 1.5
            mask[m1:] = 0.0
        live_burst *= mask

        # Layer subtle real 96kHz 5.56mm shots at exact 800 RPM burst cadence for crystal-clear transient + valley tail
        out = live_burst * 0.72
        for r in range(n_rounds):
            jitter = (0.002 * math.sin(r * 2.7))
            shot = m4_masters[r % len(m4_masters)]
            shot_var = pitch_shift_resample(shot, 1.03 + 0.025 * math.cos(r * 1.9))
            mix_add(out, shot_var, r * dt + jitter, gain=0.58)

        out = fft_eq(out, saw_eq)
        out = apply_outdoor_tail_fade(out, 0.68, 1.6)
        out = soft_master(out, drive=1.55, target_peak=0.92, target_rms=0.195)
        save_wav(OUT_AUDIO / fname, out)
        saw_masters.append(out)
    record_audition("US_M249_SAW_800RPM", saw_masters[1])

    # ------------------------------------------------------------------
    # 4. OPFOR PKM (7.62x54R, ~650 RPM) — Real PKM belt bursts + 96kHz 7.62x54R unsuppressed bark!
    # ------------------------------------------------------------------
    print("\n=== 4. OPFOR PKM (7.62x54R, 650 RPM) ===")
    pkm_specs = [
        ("SW_PKMBurst01.wav", 110.50, 4, 0.094, 1.38),
        ("SW_PKMBurst02.wav", 112.80, 6, 0.092, 1.56),
        ("SW_PKMBurst03.wav", 117.86, 7, 0.095, 1.68),
    ]
    pkm_eq = [(0, -16), (50, +1.5), (125, +4.8), (280, +3.2), (850, +2.0), (2600, +1.5), (8000, 0.0), (20000, -3)]
    pkm_masters = []
    for fname, ts, n_rounds, dt, dur in pkm_specs:
        # Authentic heavy mechanical PKM belt/gas-piston cycle from visually verified PKM live-fire clip
        live_pkm = trim_onset(pkm_live, ts, dur)
        burst_end = min(dur - 0.15, n_rounds * dt + 0.16)
        mask = np.ones(len(live_pkm))
        m0 = int(burst_end * RATE)
        m1 = min(len(live_pkm), int((burst_end + 0.35) * RATE))
        if m1 > m0:
            mask[m0:m1] = np.linspace(1.0, 0.0, m1 - m0) ** 1.6
            mask[m1:] = 0.0
        live_pkm *= mask

        # Reinforce with unsuppressed 96kHz/24-bit CC0 7.62x54R rifle muzzle cracks + deep outdoor canyon echo!
        out = live_pkm * 0.58
        for r in range(n_rounds):
            jitter = (0.003 * math.sin(r * 2.3))
            shot = mosin_shots[r % len(mosin_shots)]
            shot_var = pitch_shift_resample(shot, 0.94 + 0.03 * math.sin(r * 1.7))
            mix_add(out, shot_var, r * dt + jitter, gain=0.72)

        out = fft_eq(out, pkm_eq)
        out = apply_outdoor_tail_fade(out, 0.68, 1.6)
        out = soft_master(out, drive=1.60, target_peak=0.93, target_rms=0.205)
        save_wav(OUT_AUDIO / fname, out)
        pkm_masters.append(out)
    record_audition("OPFOR_PKM_762x54R_650RPM", pkm_masters[1])

    # ------------------------------------------------------------------
    # 5. 40 mm M203 / MK 19 LAUNCHERS (Real USMC M32 & MK 19!)
    # ------------------------------------------------------------------
    print("\n=== 5. 40 mm M203 & MK 19 LAUNCHES ===")
    m203_l = trim_onset(m32_40mm, 93.92, 0.72)
    m203_l = fft_eq(m203_l, [(0, -14), (60, +3.5), (140, +5.5), (320, +3.0), (1200, -1.5), (4000, -3.5), (18000, -8)])
    m203_l = apply_outdoor_tail_fade(m203_l, 0.50, 1.8)
    m203_l = soft_master(m203_l, drive=1.45, target_peak=0.92, target_rms=0.145)
    save_wav(OUT_AUDIO / "SW_GrenadeLaunch.wav", m203_l)

    mk19_l = trim_onset(mk19_40mm, 1.44, 0.78)
    mk19_l = fft_eq(mk19_l, [(0, -12), (55, +4.0), (130, +5.0), (350, +2.5), (1800, +1.0), (6000, -2.0), (18000, -6)])
    mk19_l = apply_outdoor_tail_fade(mk19_l, 0.55, 1.8)
    mk19_l = soft_master(mk19_l, drive=1.50, target_peak=0.93, target_rms=0.165)
    save_wav(OUT_AUDIO / "SW_MK19Launch.wav", mk19_l)

    # ------------------------------------------------------------------
    # 6. 40 mm HE & M67 FRAG DETONATIONS (Real sharp military blasts!)
    # ------------------------------------------------------------------
    print("\n=== 6. 40 mm HE & M67 FRAG DETONATIONS ===")
    # Base real explosive elements (all verified PD/CC0/US Army!)
    crack_a = trim_onset(oga_exp, 0.0, 0.95)
    crack_b = trim_onset(pd_exp10, 0.0, 2.20)
    downrange_1 = trim_onset(at4_live, 3.74, 1.75)
    downrange_2 = trim_onset(at4_live, 15.22, 1.95)
    sub_punch = trim_onset(pd_expls, 0.0, 1.50)
    rumble_tail = trim_onset(oga_chunky, 0.0, 3.20)
    boom_1 = trim_onset(sonic_boom, 0.48, 2.10)
    boom_2 = trim_onset(sonic_boom, 3.48, 2.40)

    gren_eq = [(0, -12), (42, +3.0), (95, +4.8), (220, +2.5), (900, +0.5), (2800, +2.0), (7500, +0.5), (18000, -4)]
    gren_specs = [
        ("SW_GrenadeImpact.wav",   2.05, 1.00, crack_a, crack_b, downrange_1, sub_punch, rumble_tail),
        ("SW_GrenadeImpact02.wav", 2.15, 0.94, crack_b, crack_a, downrange_2, sub_punch, rumble_tail),
        ("SW_GrenadeImpact03.wav", 1.98, 1.06, crack_a, boom_1,  downrange_1, sub_punch, rumble_tail),
    ]
    gren_masters = []
    for fname, dur, pr, l_crack, l_body, l_real, l_sub, l_tail in gren_specs:
        buf = np.zeros(int(dur * RATE), dtype=np.float64)
        mix_add(buf, pitch_shift_resample(l_crack, pr * 1.08), 0.000, gain=0.82)
        mix_add(buf, pitch_shift_resample(l_real,  pr * 1.04), 0.004, gain=0.95)
        mix_add(buf, pitch_shift_resample(l_body,  pr * 0.98), 0.008, gain=0.65)
        mix_add(buf, pitch_shift_resample(l_sub,   pr * 1.02), 0.002, gain=0.52)
        mix_add(buf, pitch_shift_resample(l_tail,  pr * 1.08), 0.035, gain=0.58)
        buf = fft_eq(buf, gren_eq)
        buf = apply_outdoor_tail_fade(buf, 0.56, 1.85)
        buf = soft_master(buf, drive=1.22, target_peak=0.95)
        save_wav(OUT_AUDIO / fname, buf)
        gren_masters.append(buf)
    record_audition("HE_40mm_M67_Detonation", gren_masters[0])

    # ------------------------------------------------------------------
    # 7. RPG-7 LAUNCH & WARHEAD DETONATION (Real USMC RPG-7 + massive HE blast!)
    # ------------------------------------------------------------------
    print("\n=== 7. RPG-7 LAUNCH & WARHEAD DETONATION ===")
    rpg_l_eq = [(0, -18), (55, +1.0), (140, +3.8), (380, +2.5), (1400, +2.2), (3800, +2.8), (9500, +1.0), (18000, -4)]
    for idx, (ts, pr) in enumerate([(48.14, 1.00), (50.92, 0.95)], 1):
        clip = trim_onset(rpg_live, ts, 1.48)
        clip = pitch_shift_resample(clip, pr)[:int(1.48 * RATE)]
        # Add subtle crisp booster crack from real M32/AK transient at t=0 for punchy ignition snap
        mix_add(clip, pitch_shift_resample(m203_l, 1.15), 0.0, gain=0.38)
        clip = fft_eq(clip, rpg_l_eq)
        clip = apply_outdoor_tail_fade(clip, 0.62, 1.6)
        clip = soft_master(clip, drive=1.55, target_peak=0.93, target_rms=0.175)
        save_wav(OUT_AUDIO / f"SW_RPGLaunch{idx:02d}.wav", clip)
        if idx == 1:
            record_audition("RPG7_Launch", clip)

    rpg_i_eq = [(0, -10), (38, +4.2), (82, +5.5), (190, +3.2), (750, +1.0), (2600, +2.6), (7500, +1.0), (18000, -3)]
    for idx, (pr, b_main, d_main) in enumerate([(0.95, boom_1, downrange_2), (0.89, boom_2, downrange_1)], 1):
        dur = 2.50
        buf = np.zeros(int(dur * RATE), dtype=np.float64)
        # Sharp violent shaped-charge snap + supersonic pressure slam + real downrange HE boom + rolling valley tail!
        mix_add(buf, pitch_shift_resample(crack_a, pr * 0.96), 0.000, gain=0.92)
        mix_add(buf, pitch_shift_resample(b_main,  pr * 1.02), 0.002, gain=1.05)
        mix_add(buf, pitch_shift_resample(d_main,  pr * 0.95), 0.008, gain=1.00)
        mix_add(buf, pitch_shift_resample(sub_punch, pr * 0.92), 0.005, gain=0.72)
        mix_add(buf, pitch_shift_resample(rumble_tail, pr * 0.96), 0.040, gain=0.88)
        buf = fft_eq(buf, rpg_i_eq)
        buf = apply_outdoor_tail_fade(buf, 0.58, 1.75)
        buf = soft_master(buf, drive=1.28, target_peak=0.96)
        save_wav(OUT_AUDIO / f"SW_RPGImpact{idx:02d}.wav", buf)
        if idx == 1:
            record_audition("RPG7_Warhead_Detonation", buf)

    # ------------------------------------------------------------------
    # 8. M136 AT-4 84 mm RECOILLESS LAUNCH & HEAVY ANTI-ARMOR DETONATION (NEW!)
    # ------------------------------------------------------------------
    print("\n=== 8. M136 AT-4 84 mm LAUNCH & ANTI-ARMOR IMPACT ===")
    at4_l_eq = [(0, -12), (45, +3.2), (110, +5.2), (280, +3.5), (1200, +1.5), (3500, +2.0), (10000, 0.0), (18000, -4)]
    for idx, (ts, dur, pr) in enumerate([(1.98, 1.65, 1.00), (13.22, 1.75, 0.96)], 1):
        # 100% real US Army M136 AT-4 live launch recordings!
        clip = trim_onset(at4_live, ts, dur)
        clip = pitch_shift_resample(clip, pr)[:int(dur * RATE)]
        clip = fft_eq(clip, at4_l_eq)
        clip = apply_outdoor_tail_fade(clip, 0.64, 1.65)
        clip = soft_master(clip, drive=1.65, target_peak=0.95, target_rms=0.215)
        save_wav(OUT_AUDIO / f"SW_AT4Launch{idx:02d}.wav", clip)
        if idx == 1:
            record_audition("US_AT4_84mm_Launch", clip)

    at4_i_eq = [(0, -8), (32, +5.5), (68, +6.8), (150, +4.0), (650, +1.2), (2400, +2.8), (7500, +1.2), (18000, -3)]
    for idx, (pr, b_main, d_main) in enumerate([(0.85, boom_2, downrange_2), (0.80, boom_1, downrange_1)], 1):
        dur = 2.85
        buf = np.zeros(int(dur * RATE), dtype=np.float64)
        # Devastating 84 mm HEAT blast: razor-sharp metallic armor-piercing crack + massive supersonic shockwave + earth-shaking sub-bass!
        mix_add(buf, pitch_shift_resample(crack_a, pr * 0.90), 0.000, gain=0.95)
        mix_add(buf, pitch_shift_resample(b_main,  pr * 0.92), 0.002, gain=1.25)
        mix_add(buf, pitch_shift_resample(d_main,  pr * 0.88), 0.006, gain=1.10)
        mix_add(buf, pitch_shift_resample(sub_punch, pr * 0.82), 0.004, gain=1.05)
        mix_add(buf, pitch_shift_resample(crack_b, pr * 0.86), 0.018, gain=0.75)
        mix_add(buf, pitch_shift_resample(rumble_tail, pr * 0.88), 0.045, gain=1.15)
        buf = fft_eq(buf, at4_i_eq)
        buf = apply_outdoor_tail_fade(buf, 0.60, 1.75)
        buf = soft_master(buf, drive=1.35, target_peak=0.98)
        save_wav(OUT_AUDIO / f"SW_AT4Impact{idx:02d}.wav", buf)
        if idx == 1:
            record_audition("US_AT4_84mm_Detonation", buf)

    # ------------------------------------------------------------------
    # 9. TECHNICAL CATASTROPHIC FUEL/AMMO COOK-OFF (NEW! 3.30 s!)
    # ------------------------------------------------------------------
    print("\n=== 9. TECHNICAL CATASTROPHIC COOK-OFF ===")
    for idx, pr in enumerate([0.78, 0.74], 1):
        dur = 3.30
        buf = np.zeros(int(dur * RATE), dtype=np.float64)
        # Initial armor breach slam + secondary catastrophic fuel-tank eruption at +0.11s + rolling metal/thunder tail!
        mix_add(buf, pitch_shift_resample(boom_2, pr * 0.90), 0.000, gain=1.20)
        mix_add(buf, pitch_shift_resample(sub_punch, pr * 0.76), 0.005, gain=1.15)
        mix_add(buf, pitch_shift_resample(downrange_2, pr * 0.82), 0.095, gain=1.10)
        mix_add(buf, pitch_shift_resample(crack_b, pr * 0.78), 0.115, gain=0.95)
        mix_add(buf, pitch_shift_resample(rumble_tail, pr * 0.80), 0.060, gain=1.35)
        buf = fft_eq(buf, at4_i_eq)
        buf = apply_outdoor_tail_fade(buf, 0.64, 1.80)
        buf = soft_master(buf, drive=1.40, target_peak=0.98)
        save_wav(OUT_AUDIO / f"SW_VehicleCookoff{idx:02d}.wav", buf)
        if idx == 1:
            record_audition("Technical_Catastrophic_Cookoff", buf)

    # ------------------------------------------------------------------
    # 10. ARMORED MAIN CANNON (Real heavy cannon concussion!)
    # ------------------------------------------------------------------
    print("\n=== 10. ARMORED VEHICLE MAIN CANNON ===")
    cannon = np.zeros(int(1.75 * RATE), dtype=np.float64)
    mix_add(cannon, pitch_shift_resample(trim_onset(at4_live, 7.75, 1.55), 0.82), 0.000, gain=1.05)
    mix_add(cannon, pitch_shift_resample(boom_1, 0.84), 0.002, gain=0.78)
    mix_add(cannon, pitch_shift_resample(sub_punch, 0.78), 0.004, gain=0.65)
    cannon = fft_eq(cannon, at4_l_eq)
    cannon = apply_outdoor_tail_fade(cannon, 0.60, 1.65)
    cannon = soft_master(cannon, drive=1.80, target_peak=0.95, target_rms=0.220)
    save_wav(OUT_AUDIO / "SW_ArmorFire.wav", cannon)

    # ------------------------------------------------------------------
    # 11. BUILD SIDE-BY-SIDE AUDITION REEL (for easy listening review!)
    # ------------------------------------------------------------------
    print("\n=== 11. BUILDING SIDE-BY-SIDE AUDITION REEL ===")
    gap = np.zeros(int(0.55 * RATE), dtype=np.float64)
    # Include existing DShK benchmark at the start so the user can directly compare every weapon against DShK!
    dshk_path = OUT_AUDIO / "SW_DShKBurst01.wav"
    reel_parts = []
    if dshk_path.exists():
        reel_parts.append(load_wav_mono(dshk_path))
        reel_parts.append(gap)
    for label, seg in audition_segments:
        reel_parts.append(seg)
        reel_parts.append(gap)
    reel = np.concatenate(reel_parts)
    save_wav(REVIEW_DIR / "riverfront-weapon-and-explosion-audition-reel.wav", reel)
    print("\nALL REAL AUDIO BANKS MASTERED SUCCESSFULLY!")


if __name__ == "__main__":
    main()

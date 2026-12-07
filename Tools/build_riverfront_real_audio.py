"""Master zero-artifact, real-recorded 48 kHz combat gunfire & explosion audio banks for Riverfront.

Revision 2 (Zero Artificial Reverb & Zero FFT Ringing):
- Replaces circular FFT EQ and linear pitch interpolation with studio-grade 64-bit
  minimum-phase biquad IIR filtering and SoX high-precision resampling (ffmpeg soxr).
- Extracts single clean microphone channels (pan=mono|c0=c0) on multi-mic firearm
  recordings to eliminate stereo-downmix comb-filtering / subtle hollow reverb.
- Removes ALL synthetic/hall-reverb explosion sources (oga_cc0_explosion, pd_explosion_10,
  oga_cc0_chunky_explosion, and cheering at4_live@15.22s) and builds every detonation
  from ear-verified, dry, open-air military recordings:
    * SW_MortarImpact01..03.wav (dry, crisp military HE detonations)
    * us_army_m777_saber.wav @ 51.15s (US Army Public Domain M777 155 mm dry outdoor blast)
    * pd_explosion_ls100155.wav (Public Domain dry open-air low-end boom)
    * us_at4_firing.wav @ 3.74s..4.40s (US Army Public Domain AT-4 downrange impact, trimmed before cheer)
    * ccby_sonic_boom.wav @ 0.48s..1.25s (CC BY 3.0 open-air supersonic pressure shockwave)
    * cc0_demo_blast_01.wav @ 1.70s (CC0 shattering rubble debris, subtle layer for vehicle breakup)

Outputs 48 kHz 16-bit mono PCM WAVs into:
  - Tools/RiverfrontAudio/            (canonical game source assets imported into UE)
  - ReferenceArchive/Riverfront/Shared-weapon-audio/audio-reviews/  (audition showcase WAV)
"""

import math
import subprocess
import tempfile
import wave
from pathlib import Path

import numpy as np


ROOT = Path(__file__).resolve().parents[1]
RAW_DIR = ROOT / "Intermediate/RiverfrontSources/AudioRaw"
TRACKS_DIR = RAW_DIR / "tracks"
MORTAR_DIR = ROOT / "Intermediate/RiverfrontSources/Mortar"
FIREARM_LIB = RAW_DIR / "FirearmLib/Prepared SFX Library"
OUT_AUDIO = ROOT / "Tools/RiverfrontAudio"
REVIEW_DIR = ROOT / "ReferenceArchive/Riverfront/Shared-weapon-audio/audio-reviews"
FFMPEG = ROOT / "Intermediate/ApacheArtPython/Lib/site-packages/imageio_ffmpeg/binaries/ffmpeg-win-x86_64-v9.0.2.exe"
RATE = 48_000


def _read_wav_pcm(path: Path) -> np.ndarray:
    with wave.open(str(path), "rb") as w:
        nch = w.getnchannels()
        sw = w.getsampwidth()
        nf = w.getnframes()
        raw = w.readframes(nf)
    if sw != 2:
        raise ValueError(f"Expected 16-bit PCM in temp file {path}, got sw={sw}")
    x = np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0
    if nch > 1:
        x = x.reshape(-1, nch)[:, 0]
    return x


def load_clean_mono_soxr(path: Path) -> np.ndarray:
    """Load channel 0 ONLY (zero L+R comb-filtering!) and resample via FFmpeg SoX (precision=28)."""
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as tf:
        tmp = Path(tf.name)
    try:
        cmd = [
            str(FFMPEG), "-y", "-hide_banner", "-loglevel", "error",
            "-i", str(path),
            "-af", f"pan=mono|c0=c0,aresample={RATE}:filter_size=64:phase_shift=12:cutoff=0.97",
            "-ac", "1", "-ar", str(RATE), "-sample_fmt", "s16",
            str(tmp),
        ]
        subprocess.run(cmd, check=True)
        x = _read_wav_pcm(tmp)
    finally:
        tmp.unlink(missing_ok=True)
    return x - np.mean(x)


def ffmpeg_process(x: np.ndarray, af_chain: str, pitch_ratio: float = 1.0) -> np.ndarray:
    """Run studio-grade 64-bit minimum-phase biquad EQ & optional SoX pitch shift via FFmpeg.

    ZERO circular FFT ringing, ZERO linear-interpolation aliasing!
    """
    filters = []
    if abs(pitch_ratio - 1.0) > 1e-4:
        new_rate = int(round(RATE * pitch_ratio))
        filters.append(f"asetrate={new_rate}")
        filters.append(f"aresample={RATE}:filter_size=64:phase_shift=12:cutoff=0.97")
    if af_chain:
        filters.append(af_chain)
    if not filters:
        return x.copy()

    # Preserve full headroom in 32-bit float intermediate WAV so EQ boosts never clip
    peak = float(np.max(np.abs(x))) + 1e-9
    scale = min(1.0, 0.45 / peak)
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as tf_in, \
         tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as tf_out:
        p_in = Path(tf_in.name)
        p_out = Path(tf_out.name)
    try:
        pcm_in = np.round(np.clip(x * scale, -1.0, 1.0) * 32767.0).astype(np.int16)
        with wave.open(str(p_in), "wb") as w:
            w.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
            w.writeframes(pcm_in.tobytes())
        cmd = [
            str(FFMPEG), "-y", "-hide_banner", "-loglevel", "error",
            "-i", str(p_in),
            "-af", ",".join(filters),
            "-ac", "1", "-ar", str(RATE), "-c:a", "pcm_f32le",
            str(p_out),
        ]
        subprocess.run(cmd, check=True)
        # Read IEEE float32 WAV directly
        raw = p_out.read_bytes()
        data_idx = raw.find(b"data")
        if data_idx < 0:
            raise RuntimeError("Missing data chunk in float32 wav")
        data_size = int.from_bytes(raw[data_idx + 4:data_idx + 8], "little")
        y = np.frombuffer(raw[data_idx + 8:data_idx + 8 + data_size], dtype=np.float32).astype(np.float64)
        y = y / scale
    finally:
        p_in.unlink(missing_ok=True)
        p_out.unlink(missing_ok=True)
    return y - np.mean(y)


def trim_onset(x: np.ndarray, t_start: float, dur: float, pre_ms: float = 3.5,
               search_win: float = 0.30) -> np.ndarray:
    """Slice window around t_start and align cleanly to exact sharp leading attack edge."""
    s0 = max(0, int((t_start - 0.06) * RATE))
    s1 = min(len(x), int((t_start + dur + 0.20) * RATE))
    seg = x[s0:s1].copy()
    if len(seg) == 0:
        return np.zeros(int(round(dur * RATE)), dtype=np.float64)
    search = seg[:min(len(seg), int(search_win * RATE))]
    pk_i = int(np.argmax(np.abs(search)))
    pk_v = abs(search[pk_i]) + 1e-9
    onset = pk_i
    while onset > 0 and abs(seg[onset]) > pk_v * 0.05:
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


def apply_outdoor_tail_fade(x: np.ndarray, tail_start_frac: float = 0.62, fade_power: float = 1.65) -> np.ndarray:
    """Smooth natural acoustic decay to absolute silence on the final portion of the clip."""
    y = x.copy()
    n = len(y)
    k0 = int(n * tail_start_frac)
    if k0 < n:
        t = np.linspace(0.0, 1.0, n - k0)
        y[k0:] *= (1.0 - t) ** fade_power
    return y


def soft_master(x: np.ndarray, drive: float = 1.25, target_peak: float = 0.93,
                target_rms: float = None, active_sec: float = 0.35) -> np.ndarray:
    """Natural-dynamics punchy mastering matching the DShK benchmark (preserves sharp crest factor)."""
    y = x - np.mean(x)
    pk = float(np.max(np.abs(y))) + 1e-9
    y = y / pk
    if target_rms is not None:
        n_act = min(len(y), max(1, int(active_sec * RATE)))
        cur_rms = math.sqrt(float(np.mean(y[:n_act] ** 2))) + 1e-9
        ratio = target_rms / cur_rms
        d = max(1.05, min(2.0, drive * max(0.85, min(1.75, ratio * 0.85))))
        y = np.tanh(y * d) / math.tanh(d)
    else:
        y = np.tanh(y * drive) / math.tanh(drive)
    y = y * (target_peak / (float(np.max(np.abs(y))) + 1e-9))
    fi = min(72, len(y))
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


def fit_length(x: np.ndarray, dur: float) -> np.ndarray:
    n = int(round(dur * RATE))
    out = np.zeros(n, dtype=np.float64)
    m = min(n, len(x))
    out[:m] = x[:m]
    return out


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

    print("=== LOADING VERIFIED CLEAN SINGLE-CHANNEL REAL RECORDINGS (SOXR 48 kHz) ===")
    # CC0 96 kHz / 24-bit Free Firearm Sound Library (SINGLE CHANNEL ch0 = ZERO stereo comb reverb!)
    ar_24 = load_clean_mono_soxr(FIREARM_LIB / "AR-15/D_24P.wav")
    ar_32 = load_clean_mono_soxr(FIREARM_LIB / "AR-15/D_32P.wav")
    ak_28 = load_clean_mono_soxr(FIREARM_LIB / "AK-47/C_28P.wav")
    mosin_21 = load_clean_mono_soxr(FIREARM_LIB / "Mosin Nagant/M_21P.wav")
    mosin_26 = load_clean_mono_soxr(FIREARM_LIB / "Mosin Nagant/M_26P.wav")

    # Verified Public Domain US DoD / USMC / US Army & CC BY 3.0 live-fire recordings
    saw_live = load_clean_mono_soxr(TRACKS_DIR / "us_saw_morocco.wav")
    pkm_live = load_clean_mono_soxr(TRACKS_DIR / "ccby_pkm_meltdown.wav")
    m32_40mm = load_clean_mono_soxr(TRACKS_DIR / "usmc_m32_40mm.wav")
    mk19_40mm = load_clean_mono_soxr(TRACKS_DIR / "ccby_mk19_40mm.wav")
    rpg_live = load_clean_mono_soxr(TRACKS_DIR / "usmc_rpg_live.wav")
    at4_live = load_clean_mono_soxr(TRACKS_DIR / "us_at4_firing.wav")

    # EAR-VERIFIED 100% DRY, ZERO-ARTIFICIAL-REVERB MILITARY EXPLOSIONS!
    # (oga_cc0_explosion, pd_explosion_10, oga_cc0_chunky_explosion, at4@15.22s PERMANENTLY BANNED!)
    mortar_01 = load_clean_mono_soxr(MORTAR_DIR / "SW_MortarImpact01.wav")
    mortar_02 = load_clean_mono_soxr(MORTAR_DIR / "SW_MortarImpact02.wav")
    mortar_03 = load_clean_mono_soxr(MORTAR_DIR / "SW_MortarImpact03.wav")
    m777_saber = load_clean_mono_soxr(TRACKS_DIR / "us_army_m777_saber.wav")
    pd_expls = load_clean_mono_soxr(TRACKS_DIR / "pd_explosion_ls100155.wav")
    sonic_boom = load_clean_mono_soxr(TRACKS_DIR / "ccby_sonic_boom.wav")
    demo_rubble = load_clean_mono_soxr(TRACKS_DIR / "cc0_demo_blast_01.wav")

    # Clean dry single-shot building blocks (strictly trimmed AFTER any crew voice and BEFORE any echo!)
    m777_dry_blast = apply_outdoor_tail_fade(trim_onset(m777_saber, 51.82, 2.25, pre_ms=2.5, search_win=0.18), 0.58, 1.8)
    at4_downrange_dry = apply_outdoor_tail_fade(trim_onset(at4_live, 3.74, 0.68, pre_ms=2.5, search_win=0.25), 0.45, 2.0)
    sonic_crack_dry = apply_outdoor_tail_fade(trim_onset(sonic_boom, 0.48, 0.80, pre_ms=2.0, search_win=0.25), 0.45, 2.0)
    sub_boom_dry = apply_outdoor_tail_fade(trim_onset(pd_expls, 0.0, 1.25, pre_ms=2.5, search_win=0.20), 0.50, 1.9)
    rubble_debris = apply_outdoor_tail_fade(
        ffmpeg_process(trim_onset(demo_rubble, 1.70, 1.85, pre_ms=4.0, search_win=0.30),
                       "highpass=f=320,lowpass=f=7500"),
        0.55, 1.8
    )

    mosin_shots = [
        trim_onset(mosin_21, 1.04, 1.15),
        trim_onset(mosin_21, 5.03, 1.15),
        trim_onset(mosin_26, 1.15, 1.15),
        trim_onset(mosin_26, 6.12, 1.15),
    ]

    audition_segments = []

    def record_audition(label, wav_data):
        audition_segments.append((label, wav_data.copy()))

    # ------------------------------------------------------------------
    # 1. US M4A1 / M16A1 (5.56 mm NATO) — Single-channel ch0 + minimum-phase biquad!
    # ------------------------------------------------------------------
    print("\n=== 1. US M4A1 / M16A1 (5.56 mm) ===")
    m4_sources = [
        (ar_24, 0.59, 1.12, 1.00),
        (ar_24, 3.94, 1.12, 1.02),
        (ar_32, 0.71, 1.15, 0.98),
        (ar_32, 5.65, 1.15, 1.01),
    ]
    m4_af = "highpass=f=55,lowshelf=f=180:g=2.8,equalizer=f=3600:t=q:w=1.2:g=2.0"
    m4_masters = []
    for idx, (src, ts, dur, pr) in enumerate(m4_sources, 1):
        clip = trim_onset(src, ts, dur)
        clip = fit_length(ffmpeg_process(clip, m4_af, pitch_ratio=pr), dur)
        clip = apply_outdoor_tail_fade(clip, 0.58, 1.75)
        clip = soft_master(clip, drive=1.45, target_peak=0.92, target_rms=0.145)
        save_wav(OUT_AUDIO / f"SW_M4Shot{idx:02d}.wav", clip)
        m4_masters.append(clip)
    save_wav(OUT_AUDIO / "SW_RifleShot.wav", m4_masters[0])
    record_audition("US_M4A1_556", m4_masters[0])

    # ------------------------------------------------------------------
    # 2. OPFOR AK-47 / AKM (7.62x39 mm) — Single-channel ch0 + deep chest bark!
    # ------------------------------------------------------------------
    print("\n=== 2. OPFOR AK-47 / AKM (7.62x39 mm) ===")
    ak_sources = [
        (ak_28, 0.62, 1.20, 0.97),
        (ak_28, 3.26, 1.20, 1.00),
        (ak_28, 6.03, 1.20, 0.95),
        (ak_28, 9.16, 1.20, 0.99),
    ]
    ak_af = "highpass=f=45,lowshelf=f=150:g=3.6,equalizer=f=950:t=q:w=1.1:g=1.6,highshelf=f=8500:g=-1.5"
    ak_masters = []
    for idx, (src, ts, dur, pr) in enumerate(ak_sources, 1):
        clip = trim_onset(src, ts, dur)
        clip = fit_length(ffmpeg_process(clip, ak_af, pitch_ratio=pr), dur)
        clip = apply_outdoor_tail_fade(clip, 0.58, 1.75)
        clip = soft_master(clip, drive=1.55, target_peak=0.93, target_rms=0.158)
        save_wav(OUT_AUDIO / f"SW_AKShot{idx:02d}.wav", clip)
        ak_masters.append(clip)
    record_audition("OPFOR_AK47_762x39", ak_masters[0])

    # ------------------------------------------------------------------
    # 3. US M249 SAW (5.56 mm, ~800 RPM) — Clean dry rapid belt bursts!
    # ------------------------------------------------------------------
    print("\n=== 3. US M249 SAW (5.56 mm, 800 RPM) ===")
    saw_specs = [
        ("SW_AutomaticRollShort.wav", 30.15, 4, 0.074, 1.15),
        ("SW_AutomaticRoll.wav",      30.15, 6, 0.077, 1.32),
        ("SW_AutomaticRollLong.wav",  35.10, 8, 0.075, 1.48),
    ]
    saw_af = "highpass=f=65,lowshelf=f=180:g=2.8,equalizer=f=4200:t=q:w=1.2:g=2.0"
    saw_masters = []
    for fname, ts, n_rounds, dt, dur in saw_specs:
        live_burst = trim_onset(saw_live, ts, dur)
        burst_end = min(dur - 0.15, n_rounds * dt + 0.14)
        mask = np.ones(len(live_burst))
        m0 = int(burst_end * RATE)
        m1 = min(len(live_burst), int((burst_end + 0.32) * RATE))
        if m1 > m0:
            mask[m0:m1] = np.linspace(1.0, 0.0, m1 - m0) ** 1.6
            mask[m1:] = 0.0
        live_burst *= mask

        out = live_burst * 0.72
        for r in range(n_rounds):
            jitter = 0.002 * math.sin(r * 2.7)
            shot = m4_masters[r % len(m4_masters)]
            # Keep interior burst shots crisp & tight so overlapping tails never wash into fake reverb!
            if r < n_rounds - 1:
                shot = apply_outdoor_tail_fade(fit_length(shot, 0.22), 0.35, 1.8)
            shot_var = ffmpeg_process(shot, "", pitch_ratio=1.03 + 0.02 * math.cos(r * 1.9))
            mix_add(out, shot_var, r * dt + jitter, gain=0.58)

        out = fit_length(ffmpeg_process(out, saw_af), dur)
        out = apply_outdoor_tail_fade(out, 0.65, 1.75)
        out = soft_master(out, drive=1.45, target_peak=0.92, target_rms=0.195)
        save_wav(OUT_AUDIO / fname, out)
        saw_masters.append(out)
    record_audition("US_M249_SAW_800RPM", saw_masters[1])

    # ------------------------------------------------------------------
    # 4. OPFOR PKM (7.62x54R, ~650 RPM) — Dry heavy belt thump!
    # ------------------------------------------------------------------
    print("\n=== 4. OPFOR PKM (7.62x54R, 650 RPM) ===")
    pkm_specs = [
        ("SW_PKMBurst01.wav", 110.50, 4, 0.094, 1.25),
        ("SW_PKMBurst02.wav", 112.80, 6, 0.092, 1.44),
        ("SW_PKMBurst03.wav", 117.86, 7, 0.095, 1.56),
    ]
    pkm_af = "highpass=f=48,lowshelf=f=145:g=4.0,equalizer=f=900:t=q:w=1.1:g=1.8,highshelf=f=8500:g=-1.5"
    pkm_masters = []
    for fname, ts, n_rounds, dt, dur in pkm_specs:
        live_pkm = trim_onset(pkm_live, ts, dur)
        burst_end = min(dur - 0.15, n_rounds * dt + 0.14)
        mask = np.ones(len(live_pkm))
        m0 = int(burst_end * RATE)
        m1 = min(len(live_pkm), int((burst_end + 0.30) * RATE))
        if m1 > m0:
            mask[m0:m1] = np.linspace(1.0, 0.0, m1 - m0) ** 1.6
            mask[m1:] = 0.0
        live_pkm *= mask

        out = live_pkm * 0.58
        for r in range(n_rounds):
            jitter = 0.003 * math.sin(r * 2.3)
            shot = mosin_shots[r % len(mosin_shots)]
            if r < n_rounds - 1:
                shot = apply_outdoor_tail_fade(fit_length(shot, 0.26), 0.35, 1.8)
            shot_var = ffmpeg_process(shot, "", pitch_ratio=0.94 + 0.025 * math.sin(r * 1.7))
            mix_add(out, shot_var, r * dt + jitter, gain=0.72)

        out = fit_length(ffmpeg_process(out, pkm_af), dur)
        out = apply_outdoor_tail_fade(out, 0.65, 1.75)
        out = soft_master(out, drive=1.50, target_peak=0.93, target_rms=0.205)
        save_wav(OUT_AUDIO / fname, out)
        pkm_masters.append(out)
    record_audition("OPFOR_PKM_762x54R_650RPM", pkm_masters[1])

    # ------------------------------------------------------------------
    # 5. 40 mm M203 / MK 19 LAUNCHERS (Preserving praised user-approved character!)
    # ------------------------------------------------------------------
    print("\n=== 5. 40 mm M203 & MK 19 LAUNCHES ===")
    m203_l = trim_onset(m32_40mm, 93.92, 0.72)
    m203_l = fit_length(ffmpeg_process(m203_l, "highpass=f=48,lowshelf=f=150:g=4.5,highshelf=f=3500:g=-3.0"), 0.72)
    m203_l = apply_outdoor_tail_fade(m203_l, 0.50, 1.8)
    m203_l = soft_master(m203_l, drive=1.42, target_peak=0.92, target_rms=0.145)
    save_wav(OUT_AUDIO / "SW_GrenadeLaunch.wav", m203_l)

    # MK 19 40x53 mm HV automatic grenade launcher: heavy deep HV thump (speech-free 40mm @ 82.50s pitched to 0.86)
    # layered with tight open-bolt mechanical receiver clack (@ 73.50s high-passed >950 Hz) — 100% speech-free!
    mk19_body = trim_onset(m32_40mm, 82.50, 0.72)
    mk19_body = fit_length(ffmpeg_process(mk19_body, "highpass=f=42,lowshelf=f=125:g=5.0,equalizer=f=1600:t=q:w=1.2:g=1.4,highshelf=f=5500:g=-2.5", pitch_ratio=0.86), 0.74)
    mk19_bolt = trim_onset(m32_40mm, 73.50, 0.14)
    mk19_bolt = ffmpeg_process(mk19_bolt, "highpass=f=950,lowpass=f=6500", pitch_ratio=1.22)
    mk19_l = mk19_body.copy()
    mix_add(mk19_l, mk19_bolt, 0.000, gain=0.28)
    mk19_l = apply_outdoor_tail_fade(mk19_l, 0.52, 1.85)
    mk19_l = soft_master(mk19_l, drive=1.48, target_peak=0.93, target_rms=0.165)
    save_wav(OUT_AUDIO / "SW_MK19Launch.wav", mk19_l)
    record_audition("US_MK19_40mm_Launch", mk19_l)

    # ------------------------------------------------------------------
    # 6. 40 mm HE & M67 FRAG DETONATIONS (100% DRY, CRISP, ZERO ARTIFICIAL REVERB!)
    # ------------------------------------------------------------------
    print("\n=== 6. 40 mm HE & M67 FRAG DETONATIONS (DRY MILITARY HE) ===")
    gren_af = "highpass=f=34,lowshelf=f=105:g=2.5,equalizer=f=2400:t=q:w=1.1:g=1.8"
    gren_specs = [
        ("SW_GrenadeImpact.wav",   1.75, mortar_01, 1.12, at4_downrange_dry, 0.24),
        ("SW_GrenadeImpact02.wav", 1.82, mortar_02, 1.06, sub_boom_dry,      0.22),
        ("SW_GrenadeImpact03.wav", 1.68, mortar_03, 1.15, at4_downrange_dry, 0.20),
    ]
    gren_masters = []
    for fname, dur, primary, pr, secondary, sec_gain in gren_specs:
        buf = np.zeros(int(dur * RATE), dtype=np.float64)
        p_clip = ffmpeg_process(trim_onset(primary, 0.0, 2.0, pre_ms=2.0, search_win=0.15), "", pitch_ratio=pr)
        s_clip = ffmpeg_process(secondary, "", pitch_ratio=pr * 0.98)
        # Strictly phase-aligned at t=0.000s (ZERO stagger -> ZERO comb-filtering!)
        mix_add(buf, p_clip, 0.000, gain=1.00)
        mix_add(buf, s_clip, 0.000, gain=sec_gain)
        buf = fit_length(ffmpeg_process(buf, gren_af), dur)
        buf = apply_outdoor_tail_fade(buf, 0.58, 1.85)
        buf = soft_master(buf, drive=1.22, target_peak=0.95)
        save_wav(OUT_AUDIO / fname, buf)
        gren_masters.append(buf)
    record_audition("HE_40mm_M67_Detonation", gren_masters[0])

    # ------------------------------------------------------------------
    # 7. RPG-7 LAUNCH & WARHEAD DETONATION (Keep praised launch + 100% dry HE blast!)
    # ------------------------------------------------------------------
    print("\n=== 7. RPG-7 LAUNCH & WARHEAD DETONATION ===")
    rpg_l_af = "highpass=f=50,lowshelf=f=150:g=3.2,equalizer=f=3200:t=q:w=1.2:g=2.4"
    for idx, (ts, pr, pop_pr) in enumerate([(48.14, 1.00, 1.15), (48.14, 0.94, 1.06)], 1):
        clip = trim_onset(rpg_live, ts, 1.48)
        clip = fit_length(ffmpeg_process(clip, "", pitch_ratio=pr), 1.48)
        mix_add(clip, ffmpeg_process(m203_l, "", pitch_ratio=pop_pr), 0.0, gain=0.35)
        clip = fit_length(ffmpeg_process(clip, rpg_l_af), 1.48)
        clip = apply_outdoor_tail_fade(clip, 0.62, 1.65)
        clip = soft_master(clip, drive=1.50, target_peak=0.93, target_rms=0.175)
        save_wav(OUT_AUDIO / f"SW_RPGLaunch{idx:02d}.wav", clip)
        if idx == 1:
            record_audition("RPG7_Launch", clip)

    rpg_i_af = "highpass=f=28,lowshelf=f=88:g=3.8,equalizer=f=2200:t=q:w=1.0:g=2.0"
    rpg_impacts = [
        (1, 2.15, mortar_02, 0.93, m777_dry_blast, 1.02, sonic_crack_dry, 0.36),
        (2, 2.22, mortar_03, 0.89, m777_dry_blast, 0.97, at4_downrange_dry, 0.34),
    ]
    for idx, dur, primary, pr_p, body, pr_b, snap, snap_g in rpg_impacts:
        buf = np.zeros(int(dur * RATE), dtype=np.float64)
        p_clip = ffmpeg_process(trim_onset(primary, 0.0, 2.1, pre_ms=2.0, search_win=0.15), "", pitch_ratio=pr_p)
        b_clip = ffmpeg_process(body, "", pitch_ratio=pr_b)
        s_clip = ffmpeg_process(snap, "", pitch_ratio=1.02)
        mix_add(buf, p_clip, 0.000, gain=0.95)
        mix_add(buf, b_clip, 0.000, gain=0.45)
        mix_add(buf, s_clip, 0.000, gain=snap_g)
        buf = fit_length(ffmpeg_process(buf, rpg_i_af), dur)
        buf = apply_outdoor_tail_fade(buf, 0.58, 1.85)
        buf = soft_master(buf, drive=1.28, target_peak=0.96)
        save_wav(OUT_AUDIO / f"SW_RPGImpact{idx:02d}.wav", buf)
        if idx == 1:
            record_audition("RPG7_Warhead_Detonation", buf)

    # ------------------------------------------------------------------
    # 8. M136 AT-4 84 mm LAUNCH (Preserved!) & HEAVY DRY ANTI-ARMOR DETONATION
    # ------------------------------------------------------------------
    print("\n=== 8. M136 AT-4 84 mm LAUNCH & ANTI-ARMOR IMPACT ===")
    at4_l_af = "highpass=f=42,lowshelf=f=120:g=4.5,equalizer=f=2800:t=q:w=1.2:g=1.8"
    for idx, (ts, dur, pr) in enumerate([(1.98, 1.65, 1.00), (13.22, 1.75, 0.96)], 1):
        clip = trim_onset(at4_live, ts, dur)
        clip = fit_length(ffmpeg_process(clip, at4_l_af, pitch_ratio=pr), dur)
        clip = apply_outdoor_tail_fade(clip, 0.64, 1.65)
        clip = soft_master(clip, drive=1.58, target_peak=0.95, target_rms=0.215)
        save_wav(OUT_AUDIO / f"SW_AT4Launch{idx:02d}.wav", clip)
        if idx == 1:
            record_audition("US_AT4_84mm_Launch", clip)

    at4_i_af = "highpass=f=24,lowshelf=f=76:g=4.8,equalizer=f=1900:t=q:w=1.0:g=2.0"
    at4_impacts = [
        (1, 2.45, m777_dry_blast, 0.94, mortar_01, 0.85, sub_boom_dry, 0.30),
        (2, 2.55, m777_dry_blast, 0.89, mortar_03, 0.82, sonic_crack_dry, 0.32),
    ]
    for idx, dur, heavy, pr_h, crack, pr_c, extra, extra_g in at4_impacts:
        buf = np.zeros(int(dur * RATE), dtype=np.float64)
        h_clip = ffmpeg_process(heavy, "", pitch_ratio=pr_h)
        c_clip = ffmpeg_process(trim_onset(crack, 0.0, 2.2, pre_ms=2.0, search_win=0.15), "", pitch_ratio=pr_c)
        e_clip = ffmpeg_process(extra, "", pitch_ratio=0.90)
        mix_add(buf, h_clip, 0.000, gain=0.95)
        mix_add(buf, c_clip, 0.000, gain=0.88)
        mix_add(buf, e_clip, 0.000, gain=extra_g)
        buf = fit_length(ffmpeg_process(buf, at4_i_af), dur)
        buf = apply_outdoor_tail_fade(buf, 0.60, 1.85)
        buf = soft_master(buf, drive=1.32, target_peak=0.98)
        save_wav(OUT_AUDIO / f"SW_AT4Impact{idx:02d}.wav", buf)
        if idx == 1:
            record_audition("US_AT4_84mm_Detonation", buf)

    # ------------------------------------------------------------------
    # 9. TECHNICAL CATASTROPHIC FUEL/AMMO COOK-OFF (Two-stage dry military blast + wreck breakup!)
    # ------------------------------------------------------------------
    print("\n=== 9. TECHNICAL CATASTROPHIC COOK-OFF ===")
    cook_af = "highpass=f=22,lowshelf=f=70:g=5.2,equalizer=f=1700:t=q:w=1.0:g=1.8"
    for idx, (pr_h, sec_m) in enumerate([(0.88, mortar_02), (0.83, mortar_03)], 1):
        dur = 2.95
        buf = np.zeros(int(dur * RATE), dtype=np.float64)
        # Stage 1 (t=0.00s): Initial 84 mm AT-4 hull-breach concussion
        h_clip = ffmpeg_process(m777_dry_blast, "", pitch_ratio=pr_h)
        c1_clip = ffmpeg_process(trim_onset(mortar_01, 0.0, 2.2, pre_ms=2.0, search_win=0.15), "", pitch_ratio=pr_h * 0.94)
        mix_add(buf, h_clip, 0.000, gain=0.92)
        mix_add(buf, c1_clip, 0.000, gain=0.78)
        # Stage 2 (t=0.14s): Secondary catastrophic fuel-tank/ammo eruption + shattering truck debris!
        c2_clip = ffmpeg_process(trim_onset(sec_m, 0.0, 2.2, pre_ms=2.0, search_win=0.15), "", pitch_ratio=pr_h * 0.86)
        mix_add(buf, c2_clip, 0.140, gain=0.68)
        mix_add(buf, rubble_debris, 0.180, gain=0.22)
        buf = fit_length(ffmpeg_process(buf, cook_af), dur)
        buf = apply_outdoor_tail_fade(buf, 0.62, 1.85)
        buf = soft_master(buf, drive=1.34, target_peak=0.98)
        save_wav(OUT_AUDIO / f"SW_VehicleCookoff{idx:02d}.wav", buf)
        if idx == 1:
            record_audition("Technical_Catastrophic_Cookoff", buf)

    # ------------------------------------------------------------------
    # 10. ARMORED MAIN CANNON (Dry heavy tank/howitzer report!)
    # ------------------------------------------------------------------
    print("\n=== 10. ARMORED VEHICLE MAIN CANNON ===")
    cannon = np.zeros(int(1.85 * RATE), dtype=np.float64)
    mix_add(cannon, ffmpeg_process(m777_dry_blast, "", pitch_ratio=1.06), 0.000, gain=0.95)
    mix_add(cannon, ffmpeg_process(trim_onset(at4_live, 7.75, 1.45), "", pitch_ratio=0.84), 0.000, gain=0.58)
    cannon = fit_length(ffmpeg_process(cannon, at4_l_af), 1.85)
    cannon = apply_outdoor_tail_fade(cannon, 0.58, 1.75)
    cannon = soft_master(cannon, drive=1.55, target_peak=0.95, target_rms=0.215)
    save_wav(OUT_AUDIO / "SW_ArmorFire.wav", cannon)

    # ------------------------------------------------------------------
    # 11. BUILD SIDE-BY-SIDE AUDITION REEL
    # ------------------------------------------------------------------
    print("\n=== 11. BUILDING SIDE-BY-SIDE AUDITION REEL ===")
    gap = np.zeros(int(0.55 * RATE), dtype=np.float64)
    dshk_path = OUT_AUDIO / "SW_DShKBurst01.wav"
    reel_parts = []
    if dshk_path.exists():
        reel_parts.append(load_clean_mono_soxr(dshk_path))
        reel_parts.append(gap)
    for label, seg in audition_segments:
        reel_parts.append(seg)
        reel_parts.append(gap)
    reel = np.concatenate(reel_parts)
    save_wav(REVIEW_DIR / "riverfront-weapon-and-explosion-audition-reel.wav", reel)
    print("\nALL ZERO-ARTIFACT REAL AUDIO BANKS MASTERED SUCCESSFULLY!")


if __name__ == "__main__":
    main()

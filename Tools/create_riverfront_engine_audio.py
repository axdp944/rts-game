"""Build seamless real-recording engine loops for the US Humvee and the Taliban Hilux technical.

Sources (downloaded to Intermediate/RiverfrontSources/AudioRaw/engines/):
  - Detroit62.ogg  -- "Detroit 6.2L Diesel Sound" by Sixthstar, CC0 (Wikimedia Commons).
    The 6.2 L Detroit Diesel V8 is the HMMWV's actual powerplant. The recording has a steady ~43 Hz idle (cylinder
    firing rate, ~650 RPM) at 6.6-9.9 s and a steady loaded rev (~84 Hz firing, ~1270 RPM) at ~4.0-5.4 s.
  - WWS_FSRTarpan239Dvandriving.ogg -- FSR Tarpan 239 D diesel van driving past, Work With Sounds / Museum of
    Municipal Engineering, CC BY 4.0, recordist Monika Widzicka (Wikimedia Commons). A clattery 4-cylinder
    turbodiesel like the Hilux's. Steady ~46 Hz firing (~1400 RPM) segment at 12.3-16.8 s and ~92 Hz firing
    (~2760 RPM) segment at 17.4-20.4 s give a real low-rev and high-rev layer.

Each vehicle gets a LOW-rev and HIGH-rev loop. The game crossfades them by speed/load and pitch-shifts both.
Loop seams are placed by cross-correlation (phase-coherent with the cylinder firing pulses) and equal-power crossfaded.
"""

from __future__ import annotations

import subprocess
import wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "Intermediate/RiverfrontSources/AudioRaw/engines"
OUT = ROOT / "Tools/RiverfrontAudio"
FFMPEG = ROOT / "Intermediate/ApacheArtPython/Lib/site-packages/imageio_ffmpeg/binaries/ffmpeg-win-x86_64-v9.0.2.exe"
RATE = 48_000


def load(path: Path) -> np.ndarray:
    with wave.open(str(path), "rb") as w:
        assert w.getframerate() == RATE and w.getnchannels() == 1
        return np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).astype(np.float64) / 32768.0


def save(path: Path, x: np.ndarray) -> None:
    pcm = np.round(np.clip(x, -1.0, 1.0) * 32767.0).astype(np.int16)
    with wave.open(str(path), "wb") as w:
        w.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        w.writeframes(pcm.tobytes())


def ffmpeg_filter(x: np.ndarray, af: str) -> np.ndarray:
    tmp_in, tmp_out = OUT / "_eng_tmp_in.wav", OUT / "_eng_tmp_out.wav"
    save(tmp_in, x)
    subprocess.run([str(FFMPEG), "-y", "-loglevel", "error", "-i", str(tmp_in), "-af", af, "-ar", str(RATE), "-ac", "1",
                    str(tmp_out)], check=True)
    y = load(tmp_out)
    tmp_in.unlink()
    tmp_out.unlink()
    return y


def flatten_envelope(x: np.ndarray, win_s: float = 0.30, floor: float = 0.15) -> np.ndarray:
    """Divide out slow level drift (pass-by approach/recede, throttle ramps) so the loop has a constant level."""
    win = int(win_s * RATE)
    sq = np.convolve(x * x, np.ones(win) / win, mode="same")
    env = np.sqrt(sq)
    env = np.maximum(env, floor * float(np.max(env)))
    return x / env


def best_seam_length(seg: np.ndarray, lmin: float, lmax: float, xf: float) -> int:
    """Pick the loop length whose tail best correlates with the head (keeps cylinder firing pulses phase-aligned)."""
    nxf = int(xf * RATE)
    head = seg[:nxf]
    head = head - head.mean()
    best_l, best_c = int(lmin * RATE), -2.0
    for l in range(int(lmin * RATE), min(int(lmax * RATE), len(seg) - nxf), 8):
        tail = seg[l:l + nxf]
        tail = tail - tail.mean()
        c = float(np.dot(head, tail) / (np.linalg.norm(head) * np.linalg.norm(tail) + 1e-12))
        if c > best_c:
            best_c, best_l = c, l
    print(f"    seam: L={best_l / RATE:.3f}s corr={best_c:.3f}")
    return best_l


def make_loop(x: np.ndarray, t0: float, t1: float, lmin: float, lmax: float, xf: float, af: str,
              target_rms: float) -> np.ndarray:
    seg = flatten_envelope(x[int(t0 * RATE):int(t1 * RATE)])
    seg = ffmpeg_filter(seg, af)
    seg = seg - seg.mean()
    l = best_seam_length(seg, lmin, lmax, xf)
    nxf = int(xf * RATE)
    th = np.linspace(0.0, np.pi / 2.0, nxf)
    w_in, w_out = np.sin(th), np.cos(th)
    loop = seg[:l].copy()
    loop[:nxf] = seg[:nxf] * w_in + seg[l:l + nxf] * w_out
    rms = float(np.sqrt(np.mean(loop ** 2))) + 1e-9
    loop *= target_rms / rms
    pk = float(np.max(np.abs(loop)))
    if pk > 0.92:
        loop = np.tanh(loop / pk * 1.2) / np.tanh(1.2) * 0.92
    # Report seam discontinuity versus typical sample-to-sample step
    step = float(np.median(np.abs(np.diff(loop))))
    jump = abs(float(loop[0] - loop[-1]))
    print(f"    rms={np.sqrt(np.mean(loop ** 2)):.3f} peak={np.max(np.abs(loop)):.3f} seam_jump={jump:.4f} (median step {step:.4f})")
    return loop


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    det = load(SRC / "cc0_detroit62_diesel.wav")
    tar = load(SRC / "ccby_tarpan239d_driving.wav")

    print("Humvee (Detroit 6.2L diesel V8) LOW idle/crawl")
    hv_low = make_loop(det, 6.55, 9.90, 2.4, 3.0, 0.30,
                       "highpass=f=28,lowshelf=f=110:g=3.0,highshelf=f=4500:g=-3.0", 0.11)
    save(OUT / "SW_HumveeEngineLow.wav", hv_low)
    print("Humvee (Detroit 6.2L diesel V8) HIGH loaded rev")
    hv_high = make_loop(det, 3.95, 5.45, 1.00, 1.15, 0.30,
                        "highpass=f=30,lowshelf=f=120:g=3.0,highshelf=f=4500:g=-3.5", 0.13)
    save(OUT / "SW_HumveeEngineHigh.wav", hv_high)

    print("Technical (4-cyl turbodiesel pickup) LOW")
    tk_low = make_loop(tar, 12.30, 16.80, 3.3, 4.1, 0.40,
                       "highpass=f=36,lowshelf=f=130:g=6.0,equalizer=f=700:t=q:w=1.0:g=2.0,highshelf=f=5200:g=-5.0", 0.10)
    save(OUT / "SW_TechnicalEngineLow.wav", tk_low)
    print("Technical (4-cyl turbodiesel pickup) HIGH")
    tk_high = make_loop(tar, 17.40, 20.40, 2.0, 2.5, 0.40,
                        "highpass=f=40,lowshelf=f=130:g=5.0,equalizer=f=900:t=q:w=1.0:g=2.0,highshelf=f=5200:g=-5.0", 0.12)
    save(OUT / "SW_TechnicalEngineHigh.wav", tk_high)
    print("ENGINE LOOPS BUILT")


if __name__ == "__main__":
    main()

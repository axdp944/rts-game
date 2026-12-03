"""Bake a high-resolution 1024x1024 2x2 RGBA sprite atlas for RPG smoke, fire, and shrapnel.

Tiles (each 512x512):
  (0, 0) Top-Left:     High-res volumetric cauliflower smoke puff A (grayscale shaded + alpha)
  (1, 0) Top-Right:    High-res volumetric cauliflower smoke puff B (alternate silhouette)
  (0, 1) Bottom-Left:  Incandescent turbulent fireball core (white-hot -> orange -> dark soot)
  (1, 1) Bottom-Right: Razor-sharp elongated shrapnel streak / hot metallic spark

Outputs:
  Intermediate/RiverfrontSources/Effects/T_RPGExplosionAtlas.png
"""

from __future__ import annotations

from pathlib import Path
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "Intermediate/RiverfrontSources/Effects/T_RPGExplosionAtlas.png"
TILE = 512


def value_noise_2d(x: np.ndarray, y: np.ndarray, seed: int) -> np.ndarray:
    xi = np.floor(x).astype(np.int64)
    yi = np.floor(y).astype(np.int64)
    xf = x - xi
    yf = y - yi
    u = xf * xf * xf * (xf * (xf * 6.0 - 15.0) + 10.0)
    v = yf * yf * yf * (yf * (yf * 6.0 - 15.0) + 10.0)

    def h(ix, iy):
        n = (ix * 374761393 + iy * 668265263 + seed * 1442695041) & 0xFFFFFFFF
        n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
        return ((n ^ (n >> 16)) & 0xFFFF).astype(np.float32) / 65535.0

    a = h(xi, yi)
    b = h(xi + 1, yi)
    c = h(xi, yi + 1)
    d = h(xi + 1, yi + 1)
    return (a * (1.0 - u) + b * u) * (1.0 - v) + (c * (1.0 - u) + d * u) * v


def fbm(x: np.ndarray, y: np.ndarray, seed: int, octaves: int = 7) -> np.ndarray:
    val = np.zeros_like(x, dtype=np.float32)
    amp = 0.5
    norm = 0.0
    cx, cy = x.copy(), y.copy()
    for k in range(octaves):
        val += amp * value_noise_2d(cx, cy, seed + k * 97)
        norm += amp
        nx = 0.80 * cx + 0.60 * cy
        ny = -0.60 * cx + 0.80 * cy
        cx = nx * 2.05 + 11.3
        cy = ny * 2.05 + 7.1
        amp *= 0.54
    return val / norm


def smoothstep(e0: float, e1: float, x: np.ndarray) -> np.ndarray:
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def make_smoke_tile(seed: int) -> np.ndarray:
    lin = np.linspace(-1.0, 1.0, TILE, dtype=np.float32)
    xx, yy = np.meshgrid(lin, lin)
    r = np.sqrt(xx * xx + yy * yy)

    # Multi-lobe cauliflower base + domain-warped 7-octave turbulence
    wx = fbm(xx * 2.6 + 3.1, yy * 2.6 - 1.7, seed + 11, octaves=6) - 0.5
    wy = fbm(xx * 2.6 - 2.3, yy * 2.6 + 4.5, seed + 29, octaves=6) - 0.5
    turb = fbm(xx * 3.1 + wx * 1.45, yy * 3.1 + wy * 1.45, seed + 53, octaves=7)
    fine = fbm(xx * 8.5 + wx * 2.2, yy * 8.5 + wy * 2.2, seed + 89, octaves=5)
    billow = np.clip(0.74 * turb + 0.26 * fine, 0.0, 1.0)

    # Volumetric top-left directional self-shadowing from shifted FBM derivative
    turb_sun = fbm((xx - 0.08) * 3.1 + wx * 1.45, (yy - 0.10) * 3.1 + wy * 1.45, seed + 53, octaves=6)
    relief = np.clip(0.56 + (billow - turb_sun) * 3.8 - yy * 0.22 - xx * 0.10, 0.0, 1.0)
    shade = 0.32 + 0.68 * relief

    # Crisp organic billowing cloud edge that hits 0.0 cleanly before tile border
    edge_r = r + (0.48 - billow) * 0.52
    alpha = (1.0 - smoothstep(0.38, 0.94, edge_r)) * smoothstep(0.18, 0.58, billow)
    # Soft circular guard so tile edges are guaranteed 0 alpha
    alpha *= (1.0 - smoothstep(0.84, 0.98, r))
    alpha = np.clip(alpha * 1.35, 0.0, 1.0)

    rgba = np.zeros((TILE, TILE, 4), dtype=np.float32)
    rgba[..., 0] = shade
    rgba[..., 1] = shade
    rgba[..., 2] = shade
    rgba[..., 3] = alpha
    return rgba


def make_fireball_tile(seed: int) -> np.ndarray:
    lin = np.linspace(-1.0, 1.0, TILE, dtype=np.float32)
    xx, yy = np.meshgrid(lin, lin)
    r = np.sqrt(xx * xx + yy * yy)

    wx = fbm(xx * 3.0 + 1.5, yy * 3.0 + 2.2, seed + 7, octaves=6) - 0.5
    wy = fbm(xx * 3.0 - 4.1, yy * 3.0 - 0.8, seed + 19, octaves=6) - 0.5
    turb = fbm(xx * 3.6 + wx * 1.6, yy * 3.6 + wy * 1.6, seed + 41, octaves=7)

    heat = np.clip((1.0 - r * 0.98) * 0.88 + (turb - 0.30) * 0.95, 0.0, 1.0)
    # Blackbody fire ramp: dark soot rim -> deep red-orange -> bright amber -> white-hot core
    c_dark = np.array([0.14, 0.06, 0.03], dtype=np.float32)
    c_red = np.array([0.92, 0.24, 0.03], dtype=np.float32)
    c_org = np.array([1.00, 0.62, 0.12], dtype=np.float32)
    c_hot = np.array([1.00, 0.96, 0.82], dtype=np.float32)

    t1 = smoothstep(0.10, 0.36, heat)[..., None]
    t2 = smoothstep(0.36, 0.66, heat)[..., None]
    t3 = smoothstep(0.66, 0.90, heat)[..., None]
    rgb = c_dark * (1 - t1) + c_red * t1
    rgb = rgb * (1 - t2) + c_org * t2
    rgb = rgb * (1 - t3) + c_hot * t3

    edge_r = r + (0.48 - turb) * 0.56
    alpha = (1.0 - smoothstep(0.22, 0.94, edge_r)) * (1.0 - smoothstep(0.84, 0.98, r))
    alpha = np.clip(alpha * 1.4, 0.0, 1.0)

    rgba = np.zeros((TILE, TILE, 4), dtype=np.float32)
    rgba[..., :3] = np.clip(rgb, 0.0, 1.0)
    rgba[..., 3] = alpha
    return rgba


def make_shrapnel_tile() -> np.ndarray:
    lin = np.linspace(-1.0, 1.0, TILE, dtype=np.float32)
    xx, yy = np.meshgrid(lin, lin)
    # Bold razor-sharp tapered metallic shrapnel streak (bright head on +X, tapered hot tail on -X)
    taper = np.clip(1.0 - (0.35 - xx) * 0.55, 0.35, 1.35)
    body = np.exp(-((xx - 0.10) ** 2) * 2.4 - (yy / taper) ** 2 * 9.5)
    core = np.exp(-((xx - 0.24) ** 2) * 7.5 - (yy / taper) ** 2 * 26.0)
    alpha = np.clip(body * 1.65, 0.0, 1.0)
    # Guard tile borders
    r = np.maximum(np.abs(xx), np.abs(yy))
    alpha *= (1.0 - smoothstep(0.86, 0.98, r))

    val = np.clip(0.65 + 0.35 * core, 0.0, 1.0)
    rgba = np.zeros((TILE, TILE, 4), dtype=np.float32)
    rgba[..., 0] = val
    rgba[..., 1] = val
    rgba[..., 2] = val
    rgba[..., 3] = alpha
    return rgba


def main() -> None:
    atlas = np.zeros((TILE * 2, TILE * 2, 4), dtype=np.float32)
    atlas[0:TILE, 0:TILE] = make_smoke_tile(101)
    atlas[0:TILE, TILE : TILE * 2] = make_smoke_tile(207)
    atlas[TILE : TILE * 2, 0:TILE] = make_fireball_tile(313)
    atlas[TILE : TILE * 2, TILE : TILE * 2] = make_shrapnel_tile()

    OUT.parent.mkdir(parents=True, exist_ok=True)
    img = Image.fromarray(np.clip(np.round(atlas * 255.0), 0, 255).astype(np.uint8), mode="RGBA")
    img.save(OUT)
    print(f"Baked {OUT} ({img.size[0]}x{img.size[1]} RGBA)")


if __name__ == "__main__":
    main()

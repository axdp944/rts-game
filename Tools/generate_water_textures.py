"""Generate seamless tileable 512x512 organic water normal & lacy foam textures
for /Game/Riverfront/Terrain/M_Riverfront_SLW (Single Layer Water).

Outputs under SourceAssets/Riverfront/Terrain/:
  - T_Water_Normal.png  (5-octave periodic fBm tangent-space wave normal map)
  - T_Water_Foam.png    (periodic Worley/cellular lacy foam + 3-octave fBm breakup)
"""

from __future__ import annotations

from pathlib import Path
import numpy as np
from PIL import Image

OUT_DIR = Path(__file__).resolve().parents[1] / "SourceAssets/Riverfront/Terrain"
SIZE = 512


def periodic_value_noise(res: int, freq: int, rng: np.random.Generator) -> np.ndarray:
    grid = rng.random((freq, freq), dtype=np.float32)
    ys = (np.arange(res, dtype=np.float32) / res) * freq
    xs = (np.arange(res, dtype=np.float32) / res) * freq
    yi = np.floor(ys).astype(np.int32)
    xi = np.floor(xs).astype(np.int32)
    yf = ys - yi
    xf = xs - xi
    # Quintic Hermite fade for zero grid artifacts
    u = xf * xf * xf * (xf * (xf * 6.0 - 15.0) + 10.0)
    v = yf * yf * yf * (yf * (yf * 6.0 - 15.0) + 10.0)
    y0 = yi[:, None] % freq
    y1 = (yi[:, None] + 1) % freq
    x0 = xi[None, :] % freq
    x1 = (xi[None, :] + 1) % freq
    n00 = grid[y0, x0]
    n10 = grid[y0, x1]
    n01 = grid[y1, x0]
    n11 = grid[y1, x1]
    nx0 = n00 * (1.0 - u[None, :]) + n10 * u[None, :]
    nx1 = n01 * (1.0 - u[None, :]) + n11 * u[None, :]
    return nx0 * (1.0 - v[:, None]) + nx1 * v[:, None]


def periodic_fbm(res: int, octaves: list[tuple[int, float]], seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    acc = np.zeros((res, res), dtype=np.float32)
    w_sum = 0.0
    for freq, amp in octaves:
        n = periodic_value_noise(res, freq, rng)
        # Rotate odd octaves via roll/transpose mix to kill axis alignment
        if freq % 2 == 0:
            n = np.roll(n.T, shift=freq * 3, axis=0)
        acc += n * amp
        w_sum += amp
    acc /= max(w_sum, 1e-6)
    return (acc - acc.min()) / max(acc.max() - acc.min(), 1e-6)


def periodic_worley_foam(res: int, cells: int, seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    pts_y = (np.arange(cells)[:, None] + rng.uniform(0.12, 0.88, (cells, cells))) / cells
    pts_x = (np.arange(cells)[None, :] + rng.uniform(0.12, 0.88, (cells, cells))) / cells

    ys = np.arange(res, dtype=np.float32) / res
    xs = np.arange(res, dtype=np.float32) / res
    cy = np.floor(ys * cells).astype(np.int32)
    cx = np.floor(xs * cells).astype(np.int32)

    d1 = np.full((res, res), 1e9, dtype=np.float32)
    d2 = np.full((res, res), 1e9, dtype=np.float32)

    for dy in (-1, 0, 1):
        ny = (cy + dy) % cells
        for dx in (-1, 0, 1):
            nx = (cx + dx) % cells
            py = pts_y[ny[:, None], nx[None, :]]
            px = pts_x[ny[:, None], nx[None, :]]
            # Shortest toroidal distance
            ry = np.abs(ys[:, None] - py)
            ry = np.minimum(ry, 1.0 - ry)
            rx = np.abs(xs[None, :] - px)
            rx = np.minimum(rx, 1.0 - rx)
            dist = np.sqrt(rx * rx + ry * ry)
            mask1 = dist < d1
            d2 = np.where(mask1, d1, np.minimum(d2, dist))
            d1 = np.where(mask1, dist, d1)

    # Ridge between adjacent bubbles -> delicate organic lacy water foam!
    edge = np.clip((d2 - d1) * cells * 2.2, 0.0, 1.0)
    lacy = 1.0 - np.power(edge, 0.55)
    return np.clip(lacy, 0.0, 1.0)


def main() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)

    # 1. T_Water_Normal.png (periodic 5-octave organic ripple heightfield -> tangent-space normal)
    h_macro = periodic_fbm(SIZE, [(3, 0.45), (5, 0.30), (9, 0.16), (17, 0.09)], seed=4201)
    h_micro = periodic_fbm(SIZE, [(11, 0.42), (23, 0.33), (41, 0.25)], seed=4202)
    h = h_macro * 0.68 + h_micro * 0.32
    # Periodic central differences
    dh_dx = (np.roll(h, -1, axis=1) - np.roll(h, 1, axis=1)) * 4.2
    dh_dy = (np.roll(h, -1, axis=0) - np.roll(h, 1, axis=0)) * 4.2
    nx = -dh_dx
    ny = -dh_dy
    nz = np.ones_like(h)
    inv_len = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz)
    nrgb = np.stack([(nx * inv_len) * 0.5 + 0.5, (ny * inv_len) * 0.5 + 0.5, (nz * inv_len) * 0.5 + 0.5], axis=-1)
    Image.fromarray(np.round(np.clip(nrgb, 0.0, 1.0) * 255.0).astype(np.uint8), mode="RGB").save(
        OUT_DIR / "T_Water_Normal.png"
    )

    # 2. T_Water_Foam.png (layered cellular lacy bubbles broken up by organic fBm)
    w_large = periodic_worley_foam(SIZE, 9, seed=7101)
    w_fine = periodic_worley_foam(SIZE, 21, seed=7102)
    breakup = periodic_fbm(SIZE, [(4, 0.50), (9, 0.32), (19, 0.18)], seed=7103)
    foam = np.clip((w_large * 0.58 + w_fine * 0.42) * (0.45 + 0.85 * breakup), 0.0, 1.0)
    # Softly brighten foam crests while keeping organic dark gaps
    foam = np.clip(np.power(foam, 1.12) * 1.18, 0.0, 1.0)
    f_u8 = np.round(foam * 255.0).astype(np.uint8)
    frgb = np.stack([f_u8, f_u8, f_u8], axis=-1)
    Image.fromarray(frgb, mode="RGB").save(OUT_DIR / "T_Water_Foam.png")

    print(f"WATER_TEXTURES_OK normal={OUT_DIR / 'T_Water_Normal.png'} foam={OUT_DIR / 'T_Water_Foam.png'}")


if __name__ == "__main__":
    main()

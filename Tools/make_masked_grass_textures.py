"""Convert Poly Haven black-background grass diffuse JPGs into alpha-masked RGBA PNGs
with iterative morphological RGB edge dilation so GPU mipmaps never bleed dark halos.

Run with:
  Intermediate\\ApacheArtPython\\Scripts\\python.exe Tools\\make_masked_grass_textures.py
"""

from pathlib import Path
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
MODELS_DIR = ROOT / "SourceAssets" / "Riverfront" / "Terrain" / "Photogrammetry" / "Models2K"
OUT_DIR = ROOT / "SourceAssets" / "Riverfront" / "Terrain"

JOBS = [
    (
        MODELS_DIR / "grass_medium_01" / "textures" / "grass_medium_01_diff_2k.jpg",
        OUT_DIR / "T_GrassMedium_Masked_RGBA.png",
        1.32,
    ),
    (
        MODELS_DIR / "grass_bermuda_01" / "textures" / "grass_bermuda_01_diff_2k.jpg",
        OUT_DIR / "T_GrassBermuda_Masked_RGBA.png",
        1.32,
    ),
]


def dilate_rgb(rgb: np.ndarray, valid: np.ndarray, iterations: int = 10) -> np.ndarray:
    """Propagate valid blade RGB outward into transparent background pixels (weighted 3x3 average)."""
    out = rgb.copy()
    mask = valid.copy()
    for _ in range(iterations):
        padded_rgb = np.pad(out * mask[..., None], ((1, 1), (1, 1), (0, 0)), mode="edge")
        padded_m = np.pad(mask.astype(np.float32), ((1, 1), (1, 1)), mode="edge")
        sum_rgb = np.zeros_like(out)
        sum_m = np.zeros_like(padded_m[1:-1, 1:-1])
        h, w = mask.shape
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if dy == 0 and dx == 0:
                    continue
                sum_rgb += padded_rgb[1 + dy : 1 + dy + h, 1 + dx : 1 + dx + w]
                sum_m += padded_m[1 + dy : 1 + dy + h, 1 + dx : 1 + dx + w]
        fill = (~mask) & (sum_m > 0.0)
        if not np.any(fill):
            break
        out[fill] = sum_rgb[fill] / sum_m[fill, None]
        mask = mask | fill
    return out


def main() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    for src_path, dst_path, bright in JOBS:
        if not src_path.is_file():
            raise FileNotFoundError(f"Missing source texture: {src_path}")
        rgb = np.asarray(Image.open(src_path).convert("RGB"), dtype=np.float32) / 255.0
        max_c = rgb.max(axis=2)
        alpha = np.clip((max_c - 0.032) / (0.085 - 0.032), 0.0, 1.0)
        valid = alpha > 0.25
        rgb_dilated = dilate_rgb(rgb, valid, iterations=10)
        rgb_lifted = np.clip(rgb_dilated * bright, 0.0, 1.0)
        rgba = np.concatenate([rgb_lifted, alpha[..., None]], axis=2)
        rgba_u8 = np.clip(np.round(rgba * 255.0), 0, 255).astype(np.uint8)
        Image.fromarray(rgba_u8, mode="RGBA").save(dst_path)
        vis_mean = rgb_lifted[valid].mean(axis=0) if np.any(valid) else np.zeros(3)
        print(
            f"MASKED_GRASS_OK {dst_path.name} size={rgba_u8.shape[1]}x{rgba_u8.shape[0]} "
            f"alpha_frac={float((alpha > 0.33).mean()):.3f} vis_mean_rgb={np.round(vis_mean, 3).tolist()}"
        )


if __name__ == "__main__":
    main()

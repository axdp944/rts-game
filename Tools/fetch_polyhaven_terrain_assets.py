"""Fetch genuine CC0 real-world photogrammetry terrain textures (4K PBR) and
scanned 3D nature models (2K GLTF) from Poly Haven (https://polyhaven.com).

Downloads into SourceAssets/Riverfront/Terrain/Photogrammetry/ and writes
sources.json with exact URLs, license (CC0), file sizes, and SHA-256 hashes.
Skips files that already exist with matching size.
"""

from __future__ import annotations

import hashlib
import json
import sys
import urllib.request
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "SourceAssets/Riverfront/Terrain/Photogrammetry"
TEX_DIR = OUT / "Textures4K"
MOD_DIR = OUT / "Models2K"
HEADERS = {"User-Agent": "ModernCombatRTS-AssetTool/1.0"}

TEX_IDS = [
    "aerial_grass_rock",
    "dirt_aerial_02",
    "cliff_side",
    "gravel_road",
    "brown_mud_rocks_01",
    "coast_sand_rocks_02",
]

# 14 core species (plus optional extra boulders/saplings listed explicitly)
MODEL_IDS = [
    # Conifers
    "pine_tree_01",
    "fir_tree_01",
    "pine_sapling_medium",
    # Broadleaf trees
    "island_tree_01",
    "island_tree_02",
    # Shrubs & scrub
    "shrub_01",
    "shrub_03",
    "wild_rooibos_bush",
    # Layered grass & ferns
    "grass_medium_01",
    "grass_bermuda_01",
    "fern_02",
    # Scanned rocks & fallen woodland debris
    "boulder_01",
    "namaqualand_boulder_02",
    "coast_rocks_01",
    "dry_branches_medium_01",
    "dead_tree_trunk",
]


def fetch_json(url: str) -> Any:
    req = urllib.request.Request(url, headers=HEADERS)
    with urllib.request.urlopen(req, timeout=30) as resp:
        return json.loads(resp.read().decode("utf-8"))


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def download(url: str, dst: Path, expected_size: int = 0) -> tuple[int, str]:
    dst.parent.mkdir(parents=True, exist_ok=True)
    if dst.is_file() and dst.stat().st_size > 0 and (expected_size == 0 or dst.stat().st_size == expected_size):
        return dst.stat().st_size, sha256_file(dst)
    req = urllib.request.Request(url, headers=HEADERS)
    with urllib.request.urlopen(req, timeout=120) as resp:
        data = resp.read()
    tmp = dst.with_suffix(dst.suffix + ".part")
    tmp.write_bytes(data)
    tmp.replace(dst)
    return len(data), hashlib.sha256(data).hexdigest()


def pick_format(entries: dict[str, Any], preferred: tuple[str, ...]) -> tuple[str, dict[str, Any]]:
    for fmt in preferred:
        if fmt in entries:
            return fmt, entries[fmt]
    first = next(iter(entries.keys()))
    return first, entries[first]


def fetch_textures(manifest: dict[str, Any]) -> None:
    TEX_DIR.mkdir(parents=True, exist_ok=True)
    map_prefs = {
        "Diffuse": ("jpg", "png"),
        "nor_dx": ("png", "jpg"),
        "arm": ("jpg", "png"),
        "Displacement": ("png", "jpg"),
    }
    for aid in TEX_IDS:
        info = fetch_json(f"https://api.polyhaven.com/files/{aid}")
        asset_rec: dict[str, Any] = {
            "id": aid,
            "license": "CC0-1.0",
            "page": f"https://polyhaven.com/a/{aid}",
            "maps": {},
        }
        for map_key, prefs in map_prefs.items():
            if map_key not in info:
                raise RuntimeError(f"Texture {aid} missing map {map_key}")
            res_key = "4k" if "4k" in info[map_key] else "2k"
            fmt, meta = pick_format(info[map_key][res_key], prefs)
            dst = TEX_DIR / f"{aid}_{map_key}_{res_key}.{fmt}"
            sz, digest = download(meta["url"], dst, int(meta.get("size", 0)))
            asset_rec["maps"][map_key] = {
                "path": str(dst.relative_to(ROOT)).replace("\\", "/"),
                "url": meta["url"],
                "resolution": res_key,
                "format": fmt,
                "bytes": sz,
                "sha256": digest,
            }
            print(f"TEX_OK {aid} {map_key} {res_key} {fmt} {sz}B", flush=True)
        manifest["textures"].append(asset_rec)


def fetch_models(manifest: dict[str, Any]) -> None:
    MOD_DIR.mkdir(parents=True, exist_ok=True)
    for aid in MODEL_IDS:
        info = fetch_json(f"https://api.polyhaven.com/files/{aid}")
        gltf_all = info.get("gltf", {})
        res_key = "2k" if "2k" in gltf_all else ("1k" if "1k" in gltf_all else next(iter(gltf_all.keys())))
        entry = gltf_all[res_key]["gltf"]
        folder = MOD_DIR / aid
        folder.mkdir(parents=True, exist_ok=True)

        gltf_name = Path(entry["url"]).name
        gltf_path = folder / gltf_name
        sz, digest = download(entry["url"], gltf_path, int(entry.get("size", 0)))

        inc_records = []
        for rel_path, inc in entry.get("include", {}).items():
            inc_dst = folder / rel_path
            isz, idigest = download(inc["url"], inc_dst, int(inc.get("size", 0)))
            inc_records.append({
                "path": str(inc_dst.relative_to(ROOT)).replace("\\", "/"),
                "url": inc["url"],
                "bytes": isz,
                "sha256": idigest,
            })

        manifest["models"].append({
            "id": aid,
            "license": "CC0-1.0",
            "page": f"https://polyhaven.com/a/{aid}",
            "resolution": res_key,
            "gltf": str(gltf_path.relative_to(ROOT)).replace("\\", "/"),
            "bytes": sz,
            "sha256": digest,
            "includes": inc_records,
        })
        print(f"MOD_OK {aid} {res_key} {gltf_name} (+{len(inc_records)} includes)", flush=True)


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    manifest: dict[str, Any] = {
        "provider": "Poly Haven (CC0-1.0 photogrammetry scans)",
        "textures": [],
        "models": [],
    }
    fetch_textures(manifest)
    fetch_models(manifest)
    (OUT / "sources.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    total_tex = sum(m["bytes"] for t in manifest["textures"] for m in t["maps"].values())
    total_mod = sum(
        m["bytes"] + sum(i["bytes"] for i in m["includes"])
        for m in manifest["models"]
    )
    print(f"ALL_POLYHAVEN_OK textures={len(manifest['textures'])} ({total_tex/1e6:.1f} MB) models={len(manifest['models'])} ({total_mod/1e6:.1f} MB)")


if __name__ == "__main__":
    main()

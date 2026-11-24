"""Fetch the CC0 material maps used by the riverfront demo."""

import argparse
import concurrent.futures
import hashlib
import json
from pathlib import Path
from urllib.request import Request, urlopen

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "Intermediate" / "RiverfrontSources"
SURFACES = {
    "Grass": "leafy_grass",
    "Asphalt": "asphalt_06",
    "Concrete": "concrete_floor_02",
    "Brick": "brick_wall_001",
    "Roof": "corrugated_iron",
    "Siding": "factory_wall",
    "Gravel": "dry_river_pebbles",
}
MAPS = {"Color": "Diffuse", "Normal": "nor_dx", "Roughness": "Rough"}


def get(url):
    request = Request(url, headers={"User-Agent": "Modern Combat RTS visual prototype"})
    with urlopen(request, timeout=35) as response:
        return response.read()


def copy_asset(target, item):
    if target.exists() and target.stat().st_size == item["size"]:
        if not item.get("md5") or hashlib.md5(target.read_bytes()).hexdigest() == item["md5"]:
            return
    raw = get(item["url"])
    if len(raw) != item["size"]:
        raise RuntimeError(f"Incomplete download: {target.name}")
    if item.get("md5") and hashlib.md5(raw).hexdigest() != item["md5"]:
        raise RuntimeError(f"Digest mismatch: {target.name}")
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(raw)


def download(name, source):
    data = json.loads(get(f"https://api.polyhaven.com/files/{source}"))
    for channel, key in MAPS.items():
        item = data[key]["1k"]["jpg"]
        target = OUTPUT / f"T_{name}_{channel}.jpg"
        copy_asset(target, item)
    return name


def download_tree():
    folder = OUTPUT / "Tree"
    data = json.loads(get("https://api.polyhaven.com/files/tree_small_02"))
    source = data["gltf"]["1k"]["gltf"]
    gltf = folder / "tree.gltf"
    copy_asset(gltf, source)
    for name, item in source["include"].items():
        target = (folder / name).resolve()
        if not target.is_relative_to(folder.resolve()):
            raise RuntimeError(f"Invalid tree dependency path: {name}")
        copy_asset(target, item)
    model = json.loads(gltf.read_text(encoding="utf-8"))
    for material in model["materials"]:
        if "leaves" in material["name"]:
            material.update(alphaMode="OPAQUE", doubleSided=True)
    (folder / "tree-import.gltf").write_text(json.dumps(model), encoding="utf-8")
    print("Verified Tree Small 02", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tree", action="store_true", help="also fetch the optional foliage source")
    options = parser.parse_args()
    OUTPUT.mkdir(parents=True, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=7) as pool:
        for material in pool.map(lambda item: download(*item), SURFACES.items()):
            print(f"Verified {material}", flush=True)
    if options.tree:
        download_tree()

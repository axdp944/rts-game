"""Verify Black Hawk GLB, encode turntable media, compose review sheet, and update manifest.

Run in the Intermediate/ApacheArtPython environment.
All manifest paths are relative to ReferenceArchive/Riverfront.
"""

import argparse
import csv
import hashlib
import json
import struct
import subprocess
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont
import imageio_ffmpeg
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
ARCHIVE = ROOT / "ReferenceArchive/Riverfront"
CATEGORY = ARCHIVE / "BlackHawk"
REVIEW = CATEGORY / "studio-reviews"
RESEARCH = CATEGORY / "source-research"


def verify_model():
    glb_path = ROOT / "SourceAssets/Riverfront/BlackHawk/UH60_BlackHawk.glb"
    data = glb_path.read_bytes()
    magic, version, size = struct.unpack_from("<4sII", data)
    assert magic == b"glTF" and version == 2 and size == len(data), "Invalid GLB header/size"
    length, kind = struct.unpack_from("<I4s", data, 12)
    assert kind == b"JSON", "First GLB chunk must be JSON"
    model = json.loads(data[20 : 20 + length])
    assert all("uri" not in b for b in model["buffers"]), "Buffers must be embedded"
    assert all("STUDIO" not in n.get("name", "") for n in model["nodes"]), "Studio objects leaked"
    names = {n.get("name") for n in model["nodes"]}
    required_pivots = {
        "UH60_BlackHawk_ART_ROOT",
        "MainRotor_PIVOT",
        "TailRotor_PIVOT",
        "PortTroopDoor_PIVOT",
        "StarboardTroopDoor_PIVOT",
        "PortMinigun_PIVOT",
        "PortMinigun_BARREL_PIVOT",
        "StarboardMinigun_PIVOT",
        "StarboardMinigun_BARREL_PIVOT",
    }
    missing = required_pivots - names
    assert not missing, f"Missing required pivots: {missing}"

    bounds = []
    main_blades = []
    tail_blades = []
    m134_barrels = []

    def matrix(node):
        if "matrix" in node:
            return np.array(node["matrix"]).reshape(4, 4).T
        m = np.eye(4)
        x, y, z, w = node.get("rotation", [0, 0, 0, 1])
        m[:3, :3] = [
            [1 - 2 * y * y - 2 * z * z, 2 * x * y - 2 * z * w, 2 * x * z + 2 * y * w],
            [2 * x * y + 2 * z * w, 1 - 2 * x * x - 2 * z * z, 2 * y * z - 2 * x * w],
            [2 * x * z - 2 * y * w, 2 * y * z + 2 * x * w, 1 - 2 * x * x - 2 * y * y],
        ]
        m[:3, :3] = m[:3, :3] @ np.diag(node.get("scale", [1, 1, 1]))
        m[:3, 3] = node.get("translation", [0, 0, 0])
        return m

    def visit(index, parent):
        node = model["nodes"][index]
        world = parent @ matrix(node)
        nname = node.get("name", "")
        if "mesh" in node:
            for primitive in model["meshes"][node["mesh"]]["primitives"]:
                a = model["accessors"][primitive["attributes"]["POSITION"]]
                corners = np.array(
                    [
                        [x, y, z, 1]
                        for x in (a["min"][0], a["max"][0])
                        for y in (a["min"][1], a["max"][1])
                        for z in (a["min"][2], a["max"][2])
                    ]
                )
                points = (world @ corners.T).T[:, :3]
                bounds.extend(points)
                if "Main composite rotor blade" in nname:
                    assert points[:, 1].min() > 3.5 and points[:, 1].max() < 4.3, f"Unexpected main blade Y height: {points[:, 1].min()}..{points[:, 1].max()}"
                    main_blades.append(nname)
                if "Tail composite rotor blade" in nname:
                    tail_blades.append(nname)
                if "M134 barrel" in nname:
                    m134_barrels.append(nname)
        for child in node.get("children", []):
            visit(child, world)

    for index in model["scenes"][model.get("scene", 0)]["nodes"]:
        visit(index, np.eye(4))

    bounds = np.array(bounds)
    assert np.isfinite(bounds).all(), "Non-finite bounds"
    assert len(main_blades) == 4, f"Expected 4 main blades, got {len(main_blades)}"
    assert len(tail_blades) == 4, f"Expected 4 tail blades, got {len(tail_blades)}"
    assert len(m134_barrels) == 12, f"Expected 12 M134 barrels (6 per side), got {len(m134_barrels)}"
    assert any(m.get("alphaMode") == "BLEND" for m in model.get("materials", [])), "Expected transparent glass material"

    info = {
        "result": "PASS",
        "glb_sha256": hashlib.sha256(data).hexdigest(),
        "glb_bytes": len(data),
        "bounds_min_y_up_m": bounds.min(0).round(4).tolist(),
        "bounds_max_y_up_m": bounds.max(0).round(4).tolist(),
        "mesh_count": len(model["meshes"]),
        "material_count": len(model["materials"]),
        "main_blades": len(main_blades),
        "tail_blades": len(tail_blades),
        "m134_barrels": len(m134_barrels),
        "checks": [
            "valid GLB header and byte length",
            "embedded buffers",
            "named root, main rotor, tail rotor, and dual M134 pivots",
            "studio excluded",
            "finite world bounds",
            "4 main blades at mast height, 4 canted tail blades, 12 M134 barrels",
            "transparent BLEND glazing material",
        ],
    }
    REVIEW.mkdir(parents=True, exist_ok=True)
    (REVIEW / "model-verification.json").write_text(json.dumps(info, indent=2) + "\n", encoding="utf-8")
    print("GLB verification passed:", json.dumps(info))
    return info


def update_manifest():
    manifest_path = ARCHIVE / "manifest.csv"
    rows = []
    if manifest_path.exists():
        with manifest_path.open(newline="", encoding="utf-8-sig") as f:
            rows = [r for r in csv.DictReader(f) if r["category"] != "BlackHawk"]

    ref_meta = {}
    ref_json = RESEARCH / "reference-sources.json"
    if ref_json.exists():
        for rec in json.loads(ref_json.read_text(encoding="utf-8")):
            ref_meta[rec["file"]] = f"{rec['description_url']} ({rec['license']})"

    new_rows = []
    for file in sorted(CATEGORY.rglob("*")):
        if not file.is_file() or file.suffix.lower() not in (".png", ".jpg", ".jpeg", ".gif", ".mp4", ".pdf"):
            continue
        rel = file.relative_to(ARCHIVE).as_posix()
        section = file.parent.name
        if section == "source-research" and file.name in ref_meta:
            src = ref_meta[file.name]
        else:
            src = "Generated from SourceAssets/Riverfront/BlackHawk/UH60_BlackHawk.blend by Tools/create_riverfront_blackhawk.py and Tools/package_riverfront_blackhawk_review.py"
        data = file.read_bytes()
        new_rows.append(
            {
                "category": "BlackHawk",
                "section": section,
                "archive_path": rel,
                "original_source": src,
                "bytes": str(len(data)),
                "sha256": hashlib.sha256(data).hexdigest(),
            }
        )

    all_rows = sorted(rows + new_rows, key=lambda r: (r["category"], r["section"], r["archive_path"]))
    with manifest_path.open("w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(
            f, fieldnames=["category", "section", "archive_path", "original_source", "bytes", "sha256"]
        )
        writer.writeheader()
        writer.writerows(all_rows)
    print(f"Updated manifest.csv with {len(new_rows)} BlackHawk entries (total {len(all_rows)} rows).")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--encode", action="store_true")
    args = parser.parse_args()

    REVIEW.mkdir(parents=True, exist_ok=True)
    verify_model()

    if args.encode:
        frames = ROOT / "Intermediate/BlackHawkTurntableFrames"
        files = sorted(frames.glob("frame-*.png"))
        if not files:
            raise RuntimeError("No turntable frames found. Run create_riverfront_blackhawk.py --turntable first.")
        subprocess.run(
            [
                imageio_ffmpeg.get_ffmpeg_exe(),
                "-y",
                "-framerate",
                "18",
                "-i",
                str(frames / "frame-%04d.png"),
                "-c:v",
                "libx264",
                "-crf",
                "19",
                "-pix_fmt",
                "yuv420p",
                "-movflags",
                "+faststart",
                str(REVIEW / "blackhawk-turntable.mp4"),
            ],
            check=True,
        )
        previews = []
        for file in files[::2]:
            with Image.open(file) as im:
                previews.append(im.convert("RGB").resize((768, 512), Image.Resampling.LANCZOS))
        previews[0].save(
            REVIEW / "blackhawk-turntable.gif",
            save_all=True,
            append_images=previews[1:],
            duration=112,
            loop=0,
            optimize=True,
        )
        print("Encoded turntable MP4 and GIF.")

    views = [
        ("blackhawk-hero.png", "FRONT QUARTER"),
        ("blackhawk-side.png", "SIDE PROFILE"),
        ("blackhawk-rear.png", "REAR QUARTER"),
        ("blackhawk-minigun-detail.png", "M134 DOOR GUNNER DETAIL"),
    ]
    if all((REVIEW / name).exists() for name, _ in views):
        sheet = Image.new("RGB", (1600, 1136), (13, 22, 29))
        fontpath = Path("C:/Windows/Fonts/bahnschrift.ttf")
        font = ImageFont.truetype(str(fontpath), 22) if fontpath.exists() else ImageFont.load_default()
        draw = ImageDraw.Draw(sheet)
        for i, (name, title) in enumerate(views):
            x = (i % 2) * 800
            y = (i // 2) * 568
            with Image.open(REVIEW / name) as im:
                im = im.convert("RGB").resize((800, 533), Image.Resampling.LANCZOS)
                sheet.paste(im, (x, y + 35))
            draw.text((x + 22, y + 8), title, font=font, fill=(185, 204, 211))
        sheet.save(REVIEW / "blackhawk-review-sheet.jpg", quality=94)
        print("Saved blackhawk-review-sheet.jpg.")

    # Write gallery markdown
    gallery = [
        "# UH-60 Black Hawk visual references and review",
        "",
        "Reference photographs were gathered from Wikimedia Commons (U.S. Army / U.S. Air Force public-domain imagery plus one CC BY-SA 3.0 M134 close-up) to guide geometry and proportions. No reference photograph pixels were used as textures; all aircraft and weapon geometry/materials were authored procedurally, while the four crew figures reuse the repository's approved Rocketbox-derived US infantry meshes and textures.",
        "",
        "## Source references",
        "",
        "- [uh60-01-us-army-uh60m-profile.jpg](source-research/uh60-01-us-army-uh60m-profile.jpg) — US Army UH-60M in flight showing CARC olive drab, open sliding troop doors, gunner window, engine nacelles, and canted tail rotor (Public domain).",
        "- [uh60-02-us-army-black-hawk.jpg](source-research/uh60-02-us-army-black-hawk.jpg) — US Army UH-60 underside/planform reference (Public domain).",
        "- [uh60-03-uh60m-cabin-open.jpg](source-research/uh60-03-uh60m-cabin-open.jpg) — US Army UH-60M grounded side profile showing open troop door, main/tailwheel stance, and tail markings (Public domain).",
        "- [uh60-04-m134-minigun-mount.jpg](source-research/uh60-04-m134-minigun-mount.jpg) — M134 7.62mm Minigun mounted on window pintle arm showing 6-barrel cluster, mid clamp, flash suppressor, drive motor, spade grips, and feed chute (CC BY-SA 3.0).",
        "- [uh60-05-m134-door-gunner-fire.jpg](source-research/uh60-05-m134-door-gunner-fire.jpg) — Door gunner helmet, posture, and window framing reference (Public domain; shows M240/GAU-21, used for gunner posture/window framing only).",
        "",
        "## Model review",
        "",
        "Generated studio renders of the actual Blender/GLB geometry (`SourceAssets/Riverfront/BlackHawk/UH60_BlackHawk.blend`).",
        "",
    ]
    for file in sorted(REVIEW.iterdir()):
        if file.suffix.lower() in (".png", ".jpg", ".gif", ".mp4"):
            gallery += [f"![{file.stem}](studio-reviews/{file.name})", ""]
    (CATEGORY / "visual-references.md").write_text("\n".join(gallery), encoding="utf-8")

    update_manifest()


if __name__ == "__main__":
    main()

"""Archive matched DShK shading captures and before/after luminance measurements."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import re
import shutil

from PIL import Image
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
ARCHIVE = ROOT / "ReferenceArchive/Riverfront"
REVIEW = ARCHIVE / "DShK-M1938/shading-review-02"
parser = argparse.ArgumentParser()
parser.add_argument("--before", action="store_true")
parser.add_argument("--verify-game", action="store_true")
args = parser.parse_args()
REVIEW.mkdir(parents=True, exist_ok=True)
manifest = ARCHIVE / "manifest.csv"
with manifest.open(newline="", encoding="utf-8-sig") as stream:
    reader = csv.DictReader(stream)
    fields = reader.fieldnames
    records = {row["archive_path"]:row for row in reader}


def record(target, source):
    relative = target.relative_to(ARCHIVE).as_posix()
    records[relative] = {"category":"DShK-M1938", "section":"shading-review-02", "archive_path":relative,
        "original_source":source, "bytes":str(target.stat().st_size),
        "sha256":hashlib.sha256(target.read_bytes()).hexdigest()}


for pose, filename in (("idle","dshk-ingame-crew.png"),("elevated","dshk-ingame-elevated-fire.png")):
    source = (ARCHIVE / "DShK-M1938/game-integration-01" if args.before else ROOT / "Intermediate/DShKShadingReview") / filename
    target = REVIEW / f"{'before' if args.before else 'after'}-{pose}.png"
    if not (args.before and target.exists()):
        shutil.copy2(source,target)
    record(target,source.relative_to(ROOT).as_posix())

if not args.before:
    # Rectangles are normalized screen regions in the matching idle captures.
    # These measurements support visual review; they are not material albedo.
    regions = {"gunner_face":(.608,.286,.644,.334), "gunner_tunic":(.590,.450,.649,.538),
        "receiver":(.504,.288,.568,.332), "ground_control":(.760,.650,.860,.720)}
    measurements = {}
    for label in ("before","after"):
        picture = np.asarray(Image.open(REVIEW/f"{label}-idle.png").convert("RGB"), dtype=float)
        height,width = picture.shape[:2]
        values = {}
        for name,(x0,y0,x1,y1) in regions.items():
            patch = picture[int(y0*height):int(y1*height),int(x0*width):int(x1*width)]
            luma = patch @ np.array([.2126,.7152,.0722])
            values[name] = {"median_luma_8bit":round(float(np.median(luma)),2),
                "dark_pixel_fraction_below_16":round(float((luma<16).mean()),4)}
        measurements[label] = values
    target = REVIEW / "measurements.json"
    target.write_text(json.dumps({"regions":regions,"measurements":measurements},indent=2)+"\n",encoding="utf-8")
    record(target,"Tools/archive_riverfront_dshk_shading.py matched screenshot measurements")
    if args.verify_game:
        game_log = ROOT/"Builds/RiverfrontOpforSquadWin64/Windows/ModernCombatRTS/Saved/Logs/ModernCombatRTS.log"
        log = game_log.read_text(encoding="utf-8-sig")
        if "Intermediate/DShKShadingReview" not in log:
            raise RuntimeError("Game log does not belong to the shading review")
        contact = re.search(r"RIVERFRONT_SUPPORT_PROOF apache_hp=(\d+) dshk_hp=(\d+)",log)
        if not contact or tuple(map(int,contact.groups())) != (104,48):
            raise RuntimeError("Expected reciprocal contact damage was not recorded")
        if "RIVERFRONT_SUPPORT_RETREAT apache_alive=1" not in log or "PROOF_TIMEOUT" in log:
            raise RuntimeError("Retreat check did not pass")
        if re.search(r"Material .*SupportUnits/.*missing usage flag",log):
            raise RuntimeError("Support material fallback detected")
        builds = {name: "Result: Succeeded" in (ROOT/f"Intermediate/dshk-shading-{name}.log").read_text()
            for name in ("build","editor-build")}
        builds["package"] = "BUILD SUCCESSFUL" in (ROOT/"Intermediate/dshk-shading-package.log").read_text()
        if not all(builds.values()):
            raise RuntimeError(f"Build verification failed: {builds}")
        target = REVIEW/"verification.json"
        target.write_text(json.dumps({"result":"PASS", "builds":builds,
            "contact_hp":{"apache":104,"dshk":48}, "retreat_survived":True,
            "support_material_fallbacks":False, "game_log":game_log.relative_to(ROOT).as_posix(),
            "visual_review":"Matched idle and elevated poses; receiver, belt, face and clothing detail; surrounding road and Apache",
            "motion_blur_disabled_for_review":True},indent=2)+"\n",encoding="utf-8")
        record(target,game_log.relative_to(ROOT).as_posix())
    (REVIEW/"README.md").write_text("""# DShK team shading correction

Matched game cameras, unit placements and capture times, with motion blur disabled.

| Before | After |
| --- | --- |
| ![Before, idle](before-idle.png) | ![After, idle](after-idle.png) |
| ![Before, elevated](before-elevated.png) | ![After, elevated](after-elevated.png) |

[Revision notes](../../../../docs/model-notes/dshk-shading.md) · [Screenshot measurements](measurements.json) · [Packaged game verification](verification.json)
""",encoding="utf-8")

with manifest.open("w",newline="",encoding="utf-8") as stream:
    writer = csv.DictWriter(stream,fieldnames=fields)
    writer.writeheader()
    writer.writerows(records[key] for key in sorted(records))
print(f"Archived {'before' if args.before else 'after'} DShK shading review.")

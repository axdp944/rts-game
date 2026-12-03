"""Preserve in-game support-unit captures and their provenance in existing galleries."""
import csv
import hashlib
import json
from pathlib import Path
import re
import shutil

ROOT = Path(__file__).resolve().parents[1]
ARCHIVE = ROOT / "ReferenceArchive/Riverfront"
CAPTURES = ROOT / "Intermediate/SupportUnitReview"
MANIFEST = ARCHIVE / "manifest.csv"
game_log = ROOT / "Builds/RiverfrontOpforSquadWin64/Windows/ModernCombatRTS/Saved/Logs/ModernCombatRTS.log"
log = game_log.read_text(encoding="utf-8-sig")
proof = re.search(r"RIVERFRONT_SUPPORT_PROOF apache_hp=(\d+) dshk_hp=(\d+)", log)
if not proof or not (0 < int(proof[1]) < 120 and 0 < int(proof[2]) < 60):
    raise RuntimeError("Missing reciprocal damage evidence in game log")
if "RIVERFRONT_SUPPORT_RETREAT apache_alive=1" not in log or "PROOF_TIMEOUT" in log:
    raise RuntimeError("Missing successful retreat evidence")
if re.search(r"Material .*SupportUnits/.*missing usage flag", log):
    raise RuntimeError("Support material fallback detected")
verification = {
    "result": "PASS", "review_command": "-RiverfrontSupportUnitsProof -ExecCmds=\"r.MotionBlurQuality 0\"",
    "apache_hp_after_contact": int(proof[1]), "dshk_hp_after_contact": int(proof[2]),
    "retreat_survived": True, "game_log": game_log.relative_to(ROOT).as_posix(),
    "support_material_fallbacks": False,
    "art_review": "Five game screenshots inspected for exterior materials, crew, elevated aim and aircraft presentation",
}

with MANIFEST.open(newline="", encoding="utf-8-sig") as stream:
    reader = csv.DictReader(stream)
    fields = reader.fieldnames
    records = {row["archive_path"]: row for row in reader}

for category, filenames in {
    "Apache": ("apache-ingame-hover.png", "apache-dshk-engagement.png", "apache-ingame-chain-gun.png"),
    "DShK-M1938": ("dshk-ingame-crew.png", "dshk-ingame-elevated-fire.png", "apache-dshk-engagement.png"),
}.items():
    folder = ARCHIVE / category / "game-integration-01"
    folder.mkdir(parents=True, exist_ok=True)
    gallery = [f"# {category} Riverfront game integration", "",
        "Captured from the Windows Development game using `-RiverfrontSupportUnitsProof` with motion blur disabled for inspection.",
        "The approved exterior geometry is imported as modular meshes. This is an authored game prototype.", "",
        "[Implementation, unit tradeoffs and limitations](../../../../docs/model-notes/apache-dshk-game-integration.md)", ""]
    for filename in filenames:
        source = CAPTURES / filename
        if not source.is_file():
            raise FileNotFoundError(source)
        target = folder / filename
        shutil.copy2(source, target)
        relative = target.relative_to(ARCHIVE).as_posix()
        records[relative] = {
            "category": category, "section": "game-integration-01", "archive_path": relative,
            "original_source": source.relative_to(ROOT).as_posix(), "bytes": str(target.stat().st_size),
            "sha256": hashlib.sha256(target.read_bytes()).hexdigest(),
        }
        gallery.extend([f"![{filename.removesuffix('.png').replace('-', ' ')}]({filename})", ""])
    (folder / "README.md").write_text("\n".join(gallery), encoding="utf-8")
    target = folder / "verification.json"
    target.write_text(json.dumps(verification, indent=2)+"\n", encoding="utf-8")
    relative = target.relative_to(ARCHIVE).as_posix()
    records[relative] = {
        "category": category, "section": "game-integration-01", "archive_path": relative,
        "original_source": game_log.relative_to(ROOT).as_posix(), "bytes": str(target.stat().st_size),
        "sha256": hashlib.sha256(target.read_bytes()).hexdigest(),
    }

with MANIFEST.open("w", newline="", encoding="utf-8") as stream:
    writer = csv.DictWriter(stream, fieldnames=fields)
    writer.writeheader()
    writer.writerows(records[key] for key in sorted(records))
print("Archived six review media records across the two existing model categories.")

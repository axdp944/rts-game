"""Bake the six OPFOR wardrobe variants from the existing infantry studio."""
from dataclasses import replace
from pathlib import Path

from export_riverfront_taliban_crew import OUTFITS, export

OUTPUT = Path(__file__).resolve().parents[1] / "Intermediate/RiverfrontOpforSquad/Outfits"
turban, pakol, scarf = OUTFITS
SQUAD = (
    ("01_Rifleman", turban),
    ("02_Rifleman", replace(scarf, head=7, shirt="8d683c", trousers="5c4e43", wrap="673b39", rig="5e6350")),
    ("03_Rifleman", replace(turban, head=2, shirt="8e7d61", trousers="73705e", wrap="716253", rig="494d43")),
    ("04_MachineGunner", pakol),
    ("05_Marksman", replace(pakol, head=8, shirt="555953", trousers="666456", wrap="4c4640", rig="62634b")),
    ("06_Launcher", scarf),
)

if __name__ == "__main__":
    export(OUTPUT, SQUAD, include_stowed_weapon=False)

"""Import Riverfront sniper team equipment GLB meshes into Unreal Engine.

Run with:
  UnrealEditor-Cmd.exe ModernCombatRTS.uproject -run=pythonscript -script=Tools/import_riverfront_sniper_equipment.py -nop4 -nosplash -unattended
"""

from __future__ import annotations

import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from riverfront_ue_import import EDITOR, import_static_mesh

ROOT = Path(unreal.Paths.project_dir()).resolve()
SNIPER_SOURCE = ROOT / "SourceAssets/Riverfront/SniperEquipment"
INFANTRY_DEST = "/Game/Riverfront/Infantry"
MESH_NAMES = (
    "SM_US_M40.glb",
    "SM_US_LeupoldScope.glb",
    "SM_OPFOR_Binoculars.glb",
    "SM_Sniper_BipodFolded.glb",
    "SM_Sniper_BipodDeployed.glb",
    "SM_Sniper_GhillieHood.glb",
    "SM_Sniper_GhillieCape.glb",
    "SM_Sniper_RifleScrim.glb",
    "SM_US_ScopeTripodProne.glb",
    "SM_US_ScopeTripodKneel.glb",
)


def main() -> None:
    if not EDITOR.does_directory_exist(INFANTRY_DEST):
        EDITOR.make_directory(INFANTRY_DEST)
    for glb_name in MESH_NAMES:
        import_static_mesh(
            SNIPER_SOURCE / glb_name,
            INFANTRY_DEST,
            disable_nanite=True,
            log_tag="SNIPER_MESH_IMPORTED",
            log_bounds=True,
        )


if __name__ == "__main__":
    main()

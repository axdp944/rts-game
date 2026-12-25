"""Import 40 mm M406 (M203) & M430 (Mk 19) grenade projectile static meshes into Unreal Engine.

Run with:
  UnrealEditor-Cmd.exe ModernCombatRTS.uproject -run=pythonscript -script=Tools/import_riverfront_grenade_ordnance.py
"""

from __future__ import annotations

import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from riverfront_ue_import import EDITOR, import_static_mesh

ROOT = Path(unreal.Paths.project_dir()).resolve()
ORDNANCE_SRC = ROOT / "SourceAssets/Riverfront/GrenadeOrdnance"
MESH_DEST = "/Game/Riverfront/Infantry"


def main() -> None:
    if not EDITOR.does_directory_exist(MESH_DEST):
        EDITOR.make_directory(MESH_DEST)
    for glb_name in ("SM_M406_40mm_Grenade.glb", "SM_M430_40mm_Grenade.glb"):
        import_static_mesh(
            ORDNANCE_SRC / glb_name,
            MESH_DEST,
            log_tag="GRENADE_ORDNANCE_IMPORTED",
            log_precision=2,
        )


if __name__ == "__main__":
    main()

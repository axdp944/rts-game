"""Import Riverfront Toyota Hilux Technical modular static meshes into Unreal Engine.

Run with:
  UnrealEditor-Cmd.exe ModernCombatRTS.uproject -run=pythonscript -script=Tools/import_riverfront_technical.py
"""

from __future__ import annotations

import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from riverfront_ue_import import EDITOR, import_static_mesh

ROOT = Path(unreal.Paths.project_dir()).resolve()
TECH_SOURCE = ROOT / "SourceAssets/Riverfront/Technical"
TECH_DEST = "/Game/Riverfront/Technical"
GLASS_NAMES = frozenset(("SM_Technical_GlassIntact", "SM_Technical_GlassBroken"))
MESH_NAMES = (
    "SM_Technical_Body",
    "SM_Technical_Hood",
    "SM_Technical_DoorL",
    "SM_Technical_DoorR",
    "SM_Technical_Tailgate",
    "SM_Technical_GlassIntact",
    "SM_Technical_GlassBroken",
    "SM_Technical_Wheel",
    "SM_Technical_Strut",
    "SM_Technical_ChassisWreck",
)


def main() -> None:
    if EDITOR.does_directory_exist(TECH_DEST):
        for asset_path in EDITOR.list_assets(TECH_DEST, recursive=True, include_folder=False):
            EDITOR.delete_asset(asset_path)
    else:
        EDITOR.make_directory(TECH_DEST)

    for name in MESH_NAMES:
        import_static_mesh(
            TECH_SOURCE / f"{name}.glb",
            TECH_DEST,
            disable_nanite=name in GLASS_NAMES,
            log_tag="TECHNICAL_MESH_IMPORTED",
            log_bounds=True,
        )

    EDITOR.save_directory(TECH_DEST, only_if_is_dirty=False, recursive=True)
    unreal.log("Riverfront Toyota Hilux Technical modular meshes import complete.")


if __name__ == "__main__":
    main()

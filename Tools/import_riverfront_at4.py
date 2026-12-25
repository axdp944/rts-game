"""Import Riverfront M136 AT4 launcher and 84mm HEAT rocket meshes into Unreal Engine.

Run with:
  UnrealEditor-Cmd.exe ModernCombatRTS.uproject -run=pythonscript -script=Tools/import_riverfront_at4.py
"""

from __future__ import annotations

import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from riverfront_ue_import import EDITOR, import_static_mesh

ROOT = Path(unreal.Paths.project_dir()).resolve()
AT4_SOURCE = ROOT / "SourceAssets/Riverfront/AT4"
INFANTRY_DEST = "/Game/Riverfront/Infantry"
MESH_NAMES = ("SM_M136_AT4_Launcher.glb", "SM_M136_AT4_Rocket.glb")


def main() -> None:
    if not EDITOR.does_directory_exist(INFANTRY_DEST):
        EDITOR.make_directory(INFANTRY_DEST)
    for glb_name in MESH_NAMES:
        import_static_mesh(AT4_SOURCE / glb_name, INFANTRY_DEST, log_tag="AT4_MESH_IMPORTED", log_bounds=True)


if __name__ == "__main__":
    main()

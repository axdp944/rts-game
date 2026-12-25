"""Import AGM-114 Hellfire, Hydra-70 rocket meshes & IR flare dispenser audio into Unreal Engine.

Run with:
  UnrealEditor-Cmd.exe ModernCombatRTS.uproject -run=pythonscript -script=Tools/import_riverfront_apache_ordnance.py
"""

from __future__ import annotations

import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from riverfront_ue_import import EDITOR, import_static_mesh, import_wav_files

ROOT = Path(unreal.Paths.project_dir()).resolve()
ORDNANCE_SRC = ROOT / "SourceAssets/Riverfront/ApacheOrdnance"
AUDIO_SRC = ROOT / "Tools/RiverfrontAudio"
MESH_DEST = "/Game/Riverfront/SupportUnits"
AUDIO_DEST = "/Game/Riverfront/Audio"


def main() -> None:
    if not EDITOR.does_directory_exist(MESH_DEST):
        EDITOR.make_directory(MESH_DEST)
    for glb_name in ("SM_AGM114_Hellfire.glb", "SM_Hydra70_Rocket.glb"):
        import_static_mesh(ORDNANCE_SRC / glb_name, MESH_DEST, log_tag="APACHE_ORDNANCE_IMPORTED")
    import_wav_files(
        AUDIO_SRC,
        ("SW_FlarePop01.wav", "SW_FlarePop02.wav"),
        AUDIO_DEST,
        pcm=False,
        log_tag="FLARE_AUDIO_IMPORTED",
        save_dir=False,
        set_destination_name=True,
    )


if __name__ == "__main__":
    main()

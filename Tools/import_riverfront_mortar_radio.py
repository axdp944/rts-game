"""Import just the Riverfront mortar radio and mortar effects Sound Waves."""

import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from riverfront_ue_import import import_wav_files

source = Path(unreal.Paths.project_intermediate_dir()).resolve() / "RiverfrontSources"
total = 0
for folder, pattern, expected in (("MortarRadio", "SW_MR_*.wav", 57), ("Mortar", "SW_Mortar*.wav", 9)):
    paths = sorted((source / folder).glob(pattern))
    if len(paths) != expected:
        raise RuntimeError(f"Expected {expected} cues in {folder}, found {len(paths)}")
    imported = import_wav_files(
        source / folder,
        [p.name for p in paths],
        f"/Game/Riverfront/Audio/{folder}",
        pcm=False,
        log_tag="RIVERFRONT_MORTAR_AUDIO_IMPORTED",
        save_dir=False,
    )
    total += len(imported)
unreal.log(f"RIVERFRONT_MORTAR_RADIO_IMPORTED count={total}")

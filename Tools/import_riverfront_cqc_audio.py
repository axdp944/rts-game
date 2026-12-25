"""Import the CQC hand-to-hand vocal WAVs into /Game/Riverfront/Audio."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from riverfront_ue_import import import_wav_files

DESTINATION = "/Game/Riverfront/Audio"
FILES = [
    "SW_MeleeGrunt01.wav",
    "SW_MeleeGrunt02.wav",
    "SW_MeleeGrunt03.wav",
    "SW_MeleeDeath01.wav",
    "SW_MeleeDeath02.wav",
    "SW_MeleeDeath03.wav",
]

recordings = Path(__file__).resolve().with_name("RiverfrontAudio")
imported = import_wav_files(recordings, FILES, DESTINATION, log_tag="RIVERFRONT_CQC_AUDIO_IMPORTED")
import unreal

unreal.log(f"RIVERFRONT_CQC_AUDIO_DONE count={len(imported)}")

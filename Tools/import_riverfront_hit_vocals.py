"""Import all 20 US & Taliban hit/wounded/medic/death vocal WAVs into /Game/Riverfront/Audio."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from riverfront_ue_import import import_wav_files

DESTINATION = "/Game/Riverfront/Audio"
FILES = [
    *(f"SW_USHitsWounded{i:02d}.wav" for i in range(1, 7)),
    *(f"SW_USHitsDeath{i:02d}.wav" for i in range(1, 5)),
    *(f"SW_OpforHitsWounded{i:02d}.wav" for i in range(1, 7)),
    *(f"SW_OpforHitsDeath{i:02d}.wav" for i in range(1, 5)),
]

recordings = Path(__file__).resolve().with_name("RiverfrontAudio")
imported = import_wav_files(recordings, FILES, DESTINATION, log_tag="RIVERFRONT_HIT_VOCAL_IMPORTED")
import unreal

unreal.log(f"RIVERFRONT_HIT_VOCAL_IMPORT_DONE count={len(imported)}")

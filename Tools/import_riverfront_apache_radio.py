"""Import the Viper-1 Apache cockpit radio WAVs into /Game/Riverfront/Audio/ApacheRadio."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from riverfront_ue_import import import_wav_files

DESTINATION = "/Game/Riverfront/Audio/ApacheRadio"
FILES = [
    "SW_AR_OnStation.wav",
    "SW_AR_TargetsSpotted.wav",
    "SW_AR_Technical.wav",
    "SW_AR_Infantry.wav",
    "SW_AR_Armor.wav",
    "SW_AR_HitStabilizers.wav",
    "SW_AR_HitHydraulics.wav",
    "SW_AR_OutOfAmmo.wav",
    "SW_AR_LowFuel.wav",
    "SW_AR_KillboxClear.wav",
]

recordings = Path(__file__).resolve().with_name("RiverfrontAudio") / "ApacheRadio"
imported = import_wav_files(recordings, FILES, DESTINATION, log_tag="RIVERFRONT_APACHE_RADIO_IMPORTED")
import unreal

unreal.log(f"RIVERFRONT_APACHE_RADIO_DONE count={len(imported)}")

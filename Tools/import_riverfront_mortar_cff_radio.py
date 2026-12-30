"""Import all generated Call-for-Fire mortar radio WAVs into /Game/Riverfront/Audio/MortarRadio/.

Run via UnrealEditor-Cmd:
  UnrealEditor-Cmd.exe ModernCombatRTS.uproject -run=pythonscript -script=Tools/import_riverfront_mortar_cff_radio.py
"""

from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT / "Tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "Tools"))

import riverfront_ue_import as ue_imp

SRC_DIR = ROOT / "Intermediate/RiverfrontMortarSound/cff_wavs"
DEST_DIR = "/Game/Riverfront/Audio/MortarRadio"


def main() -> None:
    wavs = sorted(p.name for p in SRC_DIR.glob("SW_CFF_*.wav"))
    if len(wavs) != 130:
        raise RuntimeError(f"Expected 130 SW_CFF_*.wav files in {SRC_DIR}, found {len(wavs)}")
    imported = ue_imp.import_wav_files(
        SRC_DIR,
        wavs,
        DEST_DIR,
        pcm=True,
        log_tag="CFF_AUDIO_IMPORTED",
        save_dir=True,
        set_destination_name=True,
    )
    print(f"CFF_IMPORT_ALL_OK count={len(imported)} dest={DEST_DIR}", flush=True)


if __name__ == "__main__":
    main()

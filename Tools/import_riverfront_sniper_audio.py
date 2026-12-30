"""Import sniper rifle SFX (SW_M40Shot*, SW_SVDShot*) and US Sniper Team dialogue WAVs into Unreal.

Run with:
  UnrealEditor-Cmd.exe ModernCombatRTS.uproject -NullRHI -NoSound -Unattended -NoSplash -NoPause -nop4 -run=pythonscript -script=Tools/import_riverfront_sniper_audio.py
"""

from __future__ import annotations

import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from riverfront_ue_import import import_wav_files

ROOT = Path(unreal.Paths.project_dir()).resolve()
AUDIO_SRC = ROOT / "Tools/RiverfrontAudio"
DEST = "/Game/Riverfront/Audio"

REQUIRED_SFX = (
    [f"SW_M40Shot{i:02d}.wav" for i in range(1, 4)]
    + [f"SW_SVDShot{i:02d}.wav" for i in range(1, 4)]
)


def main() -> None:
    voice_wavs = sorted(
        p.name
        for pattern in ("SW_Sniper*.wav", "SW_Spotter*.wav")
        for p in AUDIO_SRC.glob(pattern)
        if p.is_file()
    )
    if not voice_wavs:
        raise RuntimeError("No SW_Sniper*.wav files found in Tools/RiverfrontAudio")
    imported = import_wav_files(
        AUDIO_SRC,
        REQUIRED_SFX + voice_wavs,
        DEST,
        pcm=True,
        log_tag="SNIPER_AUDIO_IMPORTED",
        save_dir=True,
    )
    unreal.log(f"SNIPER_AUDIO_ALL_DONE count={len(imported)}")


if __name__ == "__main__":
    main()

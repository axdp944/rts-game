"""Build and save /Game/Maps/NaturalValley.umap via URiverfrontTerrainBuilderLibrary.

Run with:
  UnrealEditor-Cmd.exe ModernCombatRTS.uproject -run=pythonscript -script=Tools/build_natural_valley_map.py
"""

import unreal

ok = unreal.RiverfrontTerrainBuilderLibrary.build_natural_valley_landscape_map()
if not ok:
    raise RuntimeError("BuildNaturalValleyLandscapeMap returned False")
unreal.log("NATURAL_VALLEY_MAP_BUILT OK")

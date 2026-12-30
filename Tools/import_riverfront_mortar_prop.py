"""Import the modular M224 mortar deploy/carry pieces with the Unreal Python commandlet."""

from pathlib import Path
from runpy import run_path

import_prop = run_path(str(Path(__file__).with_name("import_riverfront_infantry_prop.py")))["import_prop"]
for asset_name in (
    "SM_MortarBaseplate",
    "SM_MortarBipod",
    "SM_MortarTube",
    "SM_MortarAmmoBox",
    "SM_MortarCarryTube",
    "SM_MortarCarryBipod",
    "SM_MortarCarryBaseplate",
    "SM_MortarCarryAmmoBox",
):
    import_prop(asset_name)

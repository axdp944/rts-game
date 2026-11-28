"""Import the Riverfront M249 prop from the Unreal Python commandlet."""

from pathlib import Path
from runpy import run_path

run_path(str(Path(__file__).with_name("import_riverfront_infantry_prop.py")))["import_prop"]("SM_M249_Art")

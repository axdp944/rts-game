"""Create the isolated visibility level from the saved Natural Valley environment."""
import unreal

source = "/Game/Maps/NaturalValley"
destination = "/Game/Maps/VisibilityQA"
assets = unreal.EditorAssetLibrary
if assets.does_asset_exist(destination):
    raise RuntimeError(f"Refusing to overwrite {destination}")
if not assets.duplicate_asset(source, destination) or not assets.save_asset(destination, False):
    raise RuntimeError(f"Failed to duplicate {source} to {destination}")
unreal.log("VISIBILITY_QA_CREATED")

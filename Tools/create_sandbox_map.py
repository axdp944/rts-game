"""Create the /Game/Maps/Sandbox empty level asset for the Modern Combat RTS Sandbox map.

Run with:
  UnrealEditor-Cmd.exe ModernCombatRTS.uproject -run=pythonscript -script=Tools/create_sandbox_map.py -unattended -nop4 -nosplash -NullRHI
"""

import unreal

LEVEL_PATH = "/Game/Maps/Sandbox"


def main() -> None:
    editor = unreal.EditorAssetLibrary
    if editor.does_asset_exist(LEVEL_PATH):
        unreal.log(f"SANDBOX_MAP_EXISTS {LEVEL_PATH}")
        return
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not level_sub.new_level(LEVEL_PATH):
        raise RuntimeError(f"Could not create {LEVEL_PATH}")
    level_sub.save_current_level()
    unreal.log(f"SANDBOX_MAP_CREATED {LEVEL_PATH}")


if __name__ == "__main__":
    main()

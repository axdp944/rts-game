using UnrealBuildTool;

public class ModernCombatRTSEditorTarget : TargetRules
{
    public ModernCombatRTSEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V7;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
        ExtraModuleNames.Add("ModernCombatRTS");
    }
}

using UnrealBuildTool;

public class ModernCombatRTSTarget : TargetRules
{
    public ModernCombatRTSTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V7;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
        ExtraModuleNames.Add("ModernCombatRTS");
    }
}

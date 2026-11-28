using UnrealBuildTool;

public class ModernCombatRTS : ModuleRules
{
    public ModernCombatRTS(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "AudioMixer", "ProceduralMeshComponent" });
    }
}

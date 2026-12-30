using UnrealBuildTool;

public class ModernCombatRTS : ModuleRules
{
    public ModernCombatRTS(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "InputCore", "AudioMixer",
            "ProceduralMeshComponent", "Landscape", "Foliage", "PCG",
            "Water", "NavigationSystem", "PhysicsCore", "Json", "JsonUtilities",
            "Sockets", "Networking"
        });
        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.AddRange(new[] { "UnrealEd", "LandscapeEditor", "AssetTools" });
        }
    }
}

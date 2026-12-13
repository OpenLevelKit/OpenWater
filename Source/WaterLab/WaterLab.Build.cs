using UnrealBuildTool;
public class WaterLab : ModuleRules
{
    public WaterLab(ReadOnlyTargetRules target) : base(target)
    {
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "OpenWater", "ProceduralMeshComponent" });
    }
}

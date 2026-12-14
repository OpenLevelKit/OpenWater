using UnrealBuildTool;
public class WaterLab : ModuleRules
{
    public WaterLab(ReadOnlyTargetRules target) : base(target)
    {
        PrivateDependencyModuleNames.AddRange(new[] { "RenderCore", "RHI" });
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "OpenWater", "ProceduralMeshComponent" });
    }
}

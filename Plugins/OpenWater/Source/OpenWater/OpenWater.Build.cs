using UnrealBuildTool;
public class OpenWater : ModuleRules
{
    public OpenWater(ReadOnlyTargetRules target) : base(target)
    {
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
        PrivateDependencyModuleNames.AddRange(new[] { "MeshDescription", "StaticMeshDescription", "Projects", "ProceduralMeshComponent", "RHI", "RenderCore" });
    }
}

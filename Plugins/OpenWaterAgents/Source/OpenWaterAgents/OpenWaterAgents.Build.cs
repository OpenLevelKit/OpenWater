using UnrealBuildTool;
public class OpenWaterAgents : ModuleRules
{
    public OpenWaterAgents(ReadOnlyTargetRules target) : base(target)
    {
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "UnrealEd", "RenderCore", "RHI",
            "EditorSubsystem", "ToolsetCore", "ToolsetRegistry", "ToolsetRegistryEditor", "OpenWater" });
    }
}

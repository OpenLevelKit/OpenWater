using UnrealBuildTool;

public class WaterLabEditorTarget : TargetRules
{
    public WaterLabEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("WaterLab");
    }
}

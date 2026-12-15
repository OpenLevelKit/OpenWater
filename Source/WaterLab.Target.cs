using UnrealBuildTool;

public class WaterLabTarget : TargetRules
{
    public WaterLabTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Game;
        // Development game links normally embed the full symbol file path.
        if (target.Platform == UnrealTargetPlatform.Win64)
        {
            WindowsPlatform.PdbAlternatePath = "%_PDB%";
        }
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("WaterLab");
    }
}

using UnrealBuildTool;
using System.Collections.Generic;

public class StashUnreal5EditorTarget : TargetRules
{
    public StashUnreal5EditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.AddRange(new string[] { "StashUnreal5" });
    }
}

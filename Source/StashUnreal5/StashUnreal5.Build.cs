// Copyright Stash. All Rights Reserved.
// Stash Pay Unreal Engine SDK Demo Project

using System.IO;
using UnrealBuildTool;

public class StashUnreal5 : ModuleRules
{
    public StashUnreal5(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        PublicDependencyModuleNames.AddRange(new string[] {
            "Core",
            "CoreUObject",
            "Engine",
            "InputCore",
            "Stash"
        });

        // The sample app's UI (Slate), link generator (HTTP, Json) and clipboard import (ApplicationCore).
        PrivateDependencyModuleNames.AddRange(new string[] {
            "Slate",
            "SlateCore",
            "HTTP",
            "Json",
            "ApplicationCore"
        });

        // Sample-only: example keep-alive notification icons (StashUnrealSample/Android/res/drawable/)
        if (Target.Platform == UnrealTargetPlatform.Android)
        {
            // The sample's rotation setting calls the game activity (Settings > Lock app to landscape).
            PrivateDependencyModuleNames.Add("Launch");
            AdditionalPropertiesForReceipt.Add(
                "AndroidPlugin",
                Path.Combine(ModuleDirectory, "StashUnreal5_UPL_Android.xml"));
        }
    }
}

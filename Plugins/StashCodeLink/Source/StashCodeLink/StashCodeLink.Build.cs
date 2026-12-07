// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - CodeLink build configuration (Stash Native 3.1.0)
//
// Adds the optional Stash Native CodeLink module to iOS and Android builds. It has no API of its
// own: with it in the build, UStashBlueprint::OpenScanner can scan QR codes. Without it the scanner
// reports ScannerUnavailable.

using System.IO;
using UnrealBuildTool;

public class StashCodeLink : ModuleRules
{
	public StashCodeLink(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(new string[] { "Core" });

		string ThirdPartyPath = Path.Combine(ModuleDirectory, "ThirdParty");

		if (Target.Platform == UnrealTargetPlatform.Android)
		{
			AdditionalPropertiesForReceipt.Add("AndroidPlugin", Path.Combine(ModuleDirectory, "StashCodeLink_UPL_Android.xml"));
		}
		else if (Target.Platform == UnrealTargetPlatform.IOS)
		{
			// Dynamic framework: copied into the app bundle and signed with it. The core finds the
			// scanner class at runtime, so linking the framework is all that is needed.
			string FrameworkPath = Path.Combine(ThirdPartyPath, "iOS", "StashNativeCodeLink.xcframework", "ios-arm64", "StashNativeCodeLink.framework");
			if (Directory.Exists(FrameworkPath))
			{
				PublicAdditionalFrameworks.Add(new Framework("StashNativeCodeLink", FrameworkPath, null, true));
			}
			PublicFrameworks.AddRange(new string[] { "AVFoundation" });
		}
	}
}

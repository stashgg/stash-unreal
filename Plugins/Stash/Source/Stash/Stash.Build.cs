// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Build Configuration (Stash Native 3.0.0)
//
// Runtime module only. The editor preview lives in the sibling StashEditor module (see
// Plugins/Stash/Stash.uplugin). QR code linking is the optional StashCodeLink plugin.

using System.IO;
using UnrealBuildTool;

public class Stash : ModuleRules
{
	private string ThirdPartyPath
	{
		get { return Path.GetFullPath(Path.Combine(ModuleDirectory, "ThirdParty/")); }
	}

	public Stash(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;
		// Small module with split platform .cpp files; unity + adaptive git builds can omit unchanged subfolder sources.
		bUseUnity = false;

		PublicIncludePaths.AddRange(new string[] { Path.Combine(ModuleDirectory, "Public") });
		PrivateIncludePaths.AddRange(new string[] { Path.Combine(ModuleDirectory, "Private") });

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Engine",
			"Core",
			"CoreUObject",
		});

		LoadLib(Target);
	}

	public void LoadLib(ReadOnlyTargetRules Target)
	{
		if (Target.Platform == UnrealTargetPlatform.Android)
		{
			// Launch: JNI (FAndroidApplication, FJavaWrapper). ImageWrapper, RHI and RenderCore: the
			// viewport capture for the Android portrait checkout backdrop.
			PrivateDependencyModuleNames.AddRange(new string[]
			{
				"Launch",
				"ImageWrapper",
				"RHI",
				"RenderCore",
			});

			PrivateIncludePaths.AddRange(new string[] { Path.Combine(ModuleDirectory, "Private", "Android") });

			AdditionalPropertiesForReceipt.Add("AndroidPlugin", Path.Combine(ModuleDirectory, "Stash_UPL_Android.xml"));
		}
		else if (Target.Platform == UnrealTargetPlatform.IOS)
		{
			// The Objective-C++ bridge is written for ARC.
			bEnableObjCAutomaticReferenceCounting = true;

			// ARC is not part of UBT's shared-PCH signature, so an engine SharedPCH built ARC-off
			// (by other ARC-off modules like the game module) gets reused here and fails with
			// "Objective-C automated reference counting was disabled in precompiled file ... but is
			// currently enabled". Use an explicit private PCH so this module compiles its own PCH in
			// its own (ARC-on) environment instead of the shared one.
			PrivatePCHHeaderFile = "Private/StashPrivatePCH.h";

			PrivateDependencyModuleNames.AddRange(new string[]
			{
				"Launch",
				// IOSAppDelegate.h: the presenting view controller for native cards and Safari.
				"ApplicationCore",
			});

			AdditionalPropertiesForReceipt.Add("IOSPlugin", Path.Combine(ModuleDirectory, "Stash_UPL_iOS.xml"));

			PrivateIncludePaths.AddRange(new string[] { Path.Combine(ModuleDirectory, "Private", "IOS") });

			PublicFrameworks.AddRange(new string[]
			{
				"UIKit",
				"Foundation",
				"WebKit",
				"SafariServices",
			});

			// Prebuilt StashNative xcframework, device slice. StashNative is a dynamic framework, so it
			// is copied into the app bundle (bCopyFramework) and signed with the app. UE iOS builds
			// here target devices; the simulator slice is not wired.
			string FrameworkPath = Path.Combine(ThirdPartyPath, "iOS", "StashNative.xcframework", "ios-arm64", "StashNative.framework");
			if (Directory.Exists(FrameworkPath))
			{
				PublicAdditionalFrameworks.Add(new Framework("StashNative", FrameworkPath, null, true));
				PublicIncludePaths.Add(Path.Combine(FrameworkPath, "Headers"));
			}
		}
	}
}

// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Editor module build rules (Stash Native 3.1.0)
// Editor-only module: the Stash Preview tab. Keeps UnrealEd and WebBrowser out of the runtime Stash module.

using System.IO;
using UnrealBuildTool;

public class StashEditor : ModuleRules
{
	public StashEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"Stash",
			"UnrealEd",
			"Slate",
			"SlateCore",
			"ToolMenus",
			"WorkspaceMenuStructure",
			"DeveloperSettings",
			"ImageWrapper",
			"HTTP",
			"Projects",
		});

		// Editor preview uses CEF via the engine WebBrowser module when present.
		// UE 5.7+ ships WebBrowser under Engine/Source/Runtime (not always as a .uproject plugin).
		string WebBrowserModule = Path.Combine(EngineDirectory, "Source", "Runtime", "WebBrowser", "WebBrowser.Build.cs");
		string WebBrowserPlugin = Path.Combine(EngineDirectory, "Plugins", "Runtime", "WebBrowser", "WebBrowser.uplugin");
		if (File.Exists(WebBrowserModule) || File.Exists(WebBrowserPlugin))
		{
			PrivateDependencyModuleNames.Add("WebBrowser");
			PrivateDefinitions.Add("STASH_HAS_WEBBROWSER=1");
		}
		else
		{
			PrivateDefinitions.Add("STASH_HAS_WEBBROWSER=0");
		}
	}
}

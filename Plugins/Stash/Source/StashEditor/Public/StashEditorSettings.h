// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Editor preview project settings (Stash Native 3.0.0)

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "StashEditorSettings.generated.h"

/**
 * Mobile platform the preview device emulates (drives back button, Close Browser semantics, keep-alive, chrome styling).
 * Editor-only: not BlueprintType, because an Editor-module enum in game Blueprints breaks cooking and packaged builds.
 */
UENUM()
enum class EStashPreviewPlatform : uint8
{
	iOS     UMETA(DisplayName = "iOS"),
	Android UMETA(DisplayName = "Android")
};

/** Editor-only: not BlueprintType (see EStashPreviewPlatform). */
UENUM()
enum class EStashPreviewDevicePreset : uint8
{
	iPhoneSE       UMETA(DisplayName = "iPhone SE (375x667)"),
	iPhone14       UMETA(DisplayName = "iPhone 14 (390x844)"),
	iPhone14ProMax UMETA(DisplayName = "iPhone 14 Pro Max (430x932)"),
	iPhone14Pro    UMETA(DisplayName = "iPhone 14 Pro (393x852)"),
	iPad           UMETA(DisplayName = "iPad (810x1080)"),
	iPadPro        UMETA(DisplayName = "iPad Pro (1024x1366)"),
	Pixel8         UMETA(DisplayName = "Pixel 8 (412x915)"),
	GalaxyS24      UMETA(DisplayName = "Galaxy S24 (360x780)"),
	PixelTablet    UMETA(DisplayName = "Pixel Tablet (800x1280)"),
	GalaxyTabS9    UMETA(DisplayName = "Galaxy Tab S9 (800x1280)"),
	Custom         UMETA(DisplayName = "Custom")
};

/**
 * Project settings for the Stash editor checkout preview (editor-only).
 * Edit → Project Settings → Plugins → Stash.
 */
UCLASS(Config = Editor, DefaultConfig, meta = (DisplayName = "Stash"))
class STASHEDITOR_API UStashEditorSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UStashEditorSettings();

	/** When enabled, Open Card, Open Browser and Open Scanner in the editor show in the Stash Preview panel instead of doing nothing. */
	UPROPERTY(Config, EditAnywhere, Category = "Editor Preview")
	bool bEnableEditorPreview = true;

	/**
	 * When enabled, Open Browser and checkout's external browser show inside the preview panel, where closing
	 * them fires On Browser Dismissed. When disabled, they open in the OS browser and no On Browser Dismissed follows.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Editor Preview")
	bool bOpenBrowserInPreviewPanel = true;

	/** Automatically open or focus the Stash Preview tab when a preview session starts. */
	UPROPERTY(Config, EditAnywhere, Category = "Editor Preview")
	bool bAutoOpenPreviewTab = true;

	/** Show phone chrome around the preview: bezel, status bar, notch/punch-hole, and home indicator / gesture bar. */
	UPROPERTY(Config, EditAnywhere, Category = "Editor Preview")
	bool bShowDeviceChrome = true;

	/** Overlay faint guide lines at the safe-area inset boundaries (debugging aid). */
	UPROPERTY(Config, EditAnywhere, Category = "Editor Preview")
	bool bShowSafeAreaGuides = false;

	/** Default device frame used when the preview tab opens. */
	UPROPERTY(Config, EditAnywhere, Category = "Editor Preview")
	EStashPreviewDevicePreset DefaultDevicePreset = EStashPreviewDevicePreset::iPhone14;

	/** Platform the Custom device emulates. */
	UPROPERTY(Config, EditAnywhere, Category = "Editor Preview")
	EStashPreviewPlatform CustomDevicePlatform = EStashPreviewPlatform::iOS;

	/** Custom device width, used when the preview panel selects the Custom preset. */
	UPROPERTY(Config, EditAnywhere, Category = "Editor Preview", meta = (ClampMin = "200", ClampMax = "2048"))
	float CustomDeviceWidth = 390.f;

	/** Custom device height, used when the preview panel selects the Custom preset. */
	UPROPERTY(Config, EditAnywhere, Category = "Editor Preview", meta = (ClampMin = "200", ClampMax = "2048"))
	float CustomDeviceHeight = 844.f;
};

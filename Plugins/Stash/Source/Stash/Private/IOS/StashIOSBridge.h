// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - iOS bridge to Stash Native (Stash Native 3.1.0)

#pragma once

#if PLATFORM_IOS

#include "CoreMinimal.h"
#include "StashTypes.h"

/**
 * Game-thread entry points into Stash Native on iOS (StashIOSBridge.mm). Calls are marshaled to the
 * main thread, which owns the SDK. Delegate callbacks go to UStashBlueprint::Handle*.
 */
namespace StashIOS
{
	/** Registers the SDK delegate on the main thread. Called at module startup. */
	void Initialize();

	/** Config may be null for the native defaults. */
	void OpenCard(const FString& URL, const FStashCardConfig* Config);
	void OpenBrowser(const FString& URL, const FStashBrowserConfig& Config);
	void OpenScanner(const FStashScannerConfig& Config);
	void CloseBrowser();
	void DismissBrowser();
	void Dismiss();
	void ResetPresentationState();

	/** State queries read the SDK on the main thread with a short timeout; see the .mm for why. */
	bool IsCurrentlyPresented();
	bool IsPurchaseProcessing();

	bool IsScannerAvailable();
	FString GetSdkVersion();
	void SetInspectableWebViewsEnabled(bool bEnabled);
	bool IsInspectableWebViewsEnabled();
}

#endif

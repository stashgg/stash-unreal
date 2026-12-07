// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Editor preview bridge (Stash Native 3.1.0). Runtime stub; StashEditor
// registers the implementation.

#pragma once

#include "CoreMinimal.h"
#include "StashTypes.h"

/** What the editor preview shows: a checkout card, the QR scanner, or the full-screen browser. */
enum class EStashPreviewPresentationMode : uint8
{
	Card,
	Scanner,
	Browser
};

/**
 * Editor-only preview implementation registered by StashEditor at module startup.
 * Keeps UnrealEd and WebBrowser out of the Stash runtime module. All calls run on the game thread.
 */
class STASH_API IStashEditorPreviewBridge
{
public:
	virtual ~IStashEditorPreviewBridge() = default;

	/** True when a new preview session can open now (gates the Open* calls). */
	virtual bool IsAvailable() const = 0;
	virtual bool OpenCard(const FString& URL, const FStashCardConfig& Config) = 0;
	virtual bool OpenBrowser(const FString& URL) = 0;
	virtual bool OpenScanner(const FStashScannerConfig& Config) = 0;
	/** Closes the preview browser and fires On Browser Dismissed. */
	virtual bool CloseBrowser() = 0;
	/** Closes the preview browser without an event. */
	virtual bool DismissBrowser() = 0;
	virtual bool Dismiss() = 0;
	virtual bool ResetPresentationState() = 0;
	virtual bool IsCurrentlyPresented() const = 0;
	virtual bool IsPurchaseProcessing() const = 0;
	virtual void SetAndroidKeepAliveEnabled(bool bEnabled) = 0;
	virtual void SetAndroidKeepAliveConfig(const FStashKeepAliveConfig& Config) = 0;
	virtual void SetAndroidCheckoutBackdropBytes(const TArray<uint8>& ImageBytes) = 0;
	virtual void ClearAndroidCheckoutBackdrop() = 0;
};

/** Static forwarder from UStashBlueprint to the registered editor preview bridge. */
class STASH_API FStashEditorPreviewBridge
{
public:
	static void Register(TSharedPtr<IStashEditorPreviewBridge> InBridge);
	static void Unregister();

	static bool TryOpenCard(const FString& URL, const FStashCardConfig& Config = FStashCardConfig());
	static bool TryOpenBrowser(const FString& URL);
	static bool TryOpenScanner(const FStashScannerConfig& Config = FStashScannerConfig());
	static bool TryCloseBrowser();
	static bool TryDismissBrowser();
	static bool TryDismiss();
	static bool TryResetPresentationState();
	static bool TryIsCurrentlyPresented();
	static bool TryIsPurchaseProcessing();
	static void TrySetAndroidKeepAliveEnabled(bool bEnabled);
	static void TrySetAndroidKeepAliveConfig(const FStashKeepAliveConfig& Config);
	static void TrySetAndroidCheckoutBackdropBytes(const TArray<uint8>& ImageBytes);
	static void TryClearAndroidCheckoutBackdrop();

private:
	/** The registered bridge pinned to a strong ref, or null. Keep it alive for the whole call. */
	static TSharedPtr<IStashEditorPreviewBridge> GetBridge();
};

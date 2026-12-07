// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Blueprint Function Library (Stash Native 3.1.0)

#pragma once

#include <Kismet/BlueprintFunctionLibrary.h>

#include "StashTypes.h"

#include "StashBlueprint.generated.h"

class UStashSubsystem;
struct FLatentActionInfo;

/**
 * Stash nodes for Blueprint and the C++ entry point.
 *
 * Runs on iOS and Android, where it calls Stash Native through Objective-C and JNI. In the editor,
 * card and browser calls can open the Stash Preview tab instead (Project Settings > Plugins > Stash).
 * Other platforms log a warning and do nothing.
 *
 * Call from the game thread. Results arrive as events on UStashSubsystem (Get Stash Subsystem), on the
 * game thread, in the order the SDK sent them.
 */
UCLASS()
class STASH_API UStashBlueprint : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// ========================================================================
	// Config factories
	// ========================================================================

	/**
	 * Builds a card config. Defaults are the native defaults. Use with Open Card With Config.
	 *
	 * @param OrientationPreference Portrait checkout on phones, also in landscape games.
	 * @param PreferredContentWidth Preferred content width in points (iOS) or dp (Android).
	 * @param PreferredContentHeight Preferred resting content height.
	 * @param MaximumContentHeight Height limit when the page expands the card; 0 uses all available height.
	 * @param EdgeMargin Margin between the card and the screen edges.
	 * @param bAllowDismiss Whether the player can dismiss the card.
	 * @param bAutoClose Close the card after payment success or failure.
	 */
	UFUNCTION(BlueprintPure, Category = "Stash", meta = (DisplayName = "Make Stash Card Config", AdvancedDisplay = "PreferredContentWidth,PreferredContentHeight,MaximumContentHeight,EdgeMargin"))
	static FStashCardConfig MakeStashCardConfig(
		EStashOrientationPreference OrientationPreference = EStashOrientationPreference::FollowHost,
		float PreferredContentWidth = 400.f,
		float PreferredContentHeight = 560.f,
		float MaximumContentHeight = 720.f,
		float EdgeMargin = 16.f,
		bool bAllowDismiss = true,
		bool bAutoClose = true);

	/** Builds a browser config for Open Browser With Config. */
	UFUNCTION(BlueprintPure, Category = "Stash", meta = (DisplayName = "Make Stash Browser Config"))
	static FStashBrowserConfig MakeStashBrowserConfig(EStashOrientationPreference OrientationPreference = EStashOrientationPreference::FollowHost);

	/** Builds a scanner config for Open Scanner With Config. Empty strings keep the built-in wording. */
	UFUNCTION(BlueprintPure, Category = "Stash", meta = (DisplayName = "Make Stash Scanner Config"))
	static FStashScannerConfig MakeStashScannerConfig(
		FString HeaderText,
		FString CalloutTitle,
		FString CalloutSubtitle,
		FString CameraUnavailableText,
		FString ConnectedText,
		bool bShowCallout = true,
		FString InvalidCodeText = TEXT(""));

	/**
	 * Builds a keep-alive config for Set Android Keep Alive Config (Android only).
	 *
	 * @param NotificationTitle Notification title while the player is outside the game.
	 * @param NotificationText Notification text.
	 * @param NotificationIconDrawableName Drawable base name in the game APK (no @drawable/, no extension); empty for the SDK default.
	 */
	UFUNCTION(BlueprintPure, Category = "Stash", meta = (DisplayName = "Make Stash Keep Alive Config"))
	static FStashKeepAliveConfig MakeStashKeepAliveConfig(
		FString NotificationTitle,
		FString NotificationText,
		FString NotificationIconDrawableName = TEXT(""));

	// ========================================================================
	// Checkout card
	// ========================================================================

	/** Opens a checkout card with the native defaults. Ignored while a card or the scanner is presented, or on iOS while Safari from Open Browser is open. */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Open Card"))
	static void OpenCard(const FString& URL);

	/** Opens a checkout card with a config (Make Stash Card Config). Ignored while a card, the scanner, or on iOS Safari from Open Browser is presented. */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Open Card With Config"))
	static void OpenCardWithConfig(const FString& URL, const FStashCardConfig& Config);

	/**
	 * True while a card or the scanner is presented, including the frame in which it was opened. A browser opened
	 * with Open Browser counts on iOS but not on Android; a card under a browser counts on both.
	 * BlueprintCallable rather than Pure: it crosses into Java or the iOS main thread.
	 */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Is Currently Presented"))
	static bool IsCurrentlyPresented();

	/** True while checkout is processing a purchase. The player cannot dismiss the card meanwhile. */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Is Purchase Processing"))
	static bool IsPurchaseProcessing();

	/**
	 * Dismisses the presented card or scanner, also while a purchase is processing, and fires On Card Dismissed or
	 * On Scanner Dismissed. On iOS it also closes Safari from Open Browser, firing On Browser Dismissed.
	 */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Dismiss"))
	static void Dismiss();

	/** Tears down any card, scanner or browser immediately, without events. Use when the game leaves the flow for good. */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Reset Presentation State"))
	static void ResetPresentationState();

	// ========================================================================
	// System browser
	// ========================================================================

	/** Opens a URL in Safari (SFSafariViewController) on iOS or Chrome Custom Tabs on Android. Fires On Browser Dismissed when it closes. */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Open Browser"))
	static void OpenBrowser(const FString& URL);

	/** Opens a URL in the browser with a config (Make Stash Browser Config). The config applies on iOS only. */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Open Browser With Config"))
	static void OpenBrowserWithConfig(const FString& URL, const FStashBrowserConfig& Config);

	/**
	 * Closes the browser. iOS: closes Safari opened by Open Browser or by checkout, and fires On Browser Dismissed.
	 * Android: closes a browser that checkout opened over the card with keepOpen; Custom Tabs from Open Browser cannot be closed.
	 */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Close Browser"))
	static void CloseBrowser();

	/** iOS only: closes Safari without any event, for example when the payment deep link has arrived. No effect on Android. */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Dismiss Browser (iOS)"))
	static void DismissBrowser();

	// ========================================================================
	// QR code linking (requires the StashCodeLink plugin)
	// ========================================================================

	/**
	 * Opens the QR scanner in a native card. Results arrive as On Qr Code Scanned, On Scanner Dismissed or On Scanner Error.
	 * Without the StashCodeLink plugin, On Scanner Error fires with ScannerUnavailable and nothing opens.
	 */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Open Scanner"))
	static void OpenScanner();

	/** Opens the QR scanner with custom text (Make Stash Scanner Config). */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Open Scanner With Config"))
	static void OpenScannerWithConfig(const FStashScannerConfig& Config);

	/** True when the StashCodeLink module is in the build (and on Android, its CameraX and ZXing libraries). */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Is Scanner Available"))
	static bool IsScannerAvailable();

	// ========================================================================
	// SDK information and settings
	// ========================================================================

	/** The Stash Native SDK version in the build, for example "3.0.0". Empty on other platforms. */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Get Stash SDK Version"))
	static FString GetSdkVersion();

	/**
	 * Makes checkout web views inspectable (Safari Web Inspector, chrome://inspect). Off by default.
	 * For debug and QA builds only; set it before opening a card.
	 */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Set Inspectable Web Views Enabled"))
	static void SetInspectableWebViewsEnabled(bool bEnabled);

	/** Whether checkout web views are inspectable. */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Is Inspectable Web Views Enabled"))
	static bool IsInspectableWebViewsEnabled();

	// ========================================================================
	// Android: keep-alive service and portrait backdrop
	// ========================================================================

	/**
	 * (Android) Starts a short foreground service while the browser is open, so low-memory devices are less likely to
	 * kill the game. Default off. No effect on iOS.
	 */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Set Android Keep Alive Enabled"))
	static void SetAndroidKeepAliveEnabled(bool bEnabled);

	/** (Android) Whether the keep-alive service is enabled. False on iOS. */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Is Android Keep Alive Enabled"))
	static bool IsAndroidKeepAliveEnabled();

	/** (Android) Notification title, text and icon for the keep-alive service. No effect on iOS. */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Set Android Keep Alive Config"))
	static void SetAndroidKeepAliveConfig(const FStashKeepAliveConfig& Config);

	/**
	 * (Android) PNG or JPEG bytes shown behind the next portrait card in a landscape game, to hide the rotation.
	 * Consumed by the next card that opens. Prefer filling Android Checkout Backdrop on the card config. No effect on iOS.
	 */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Set Android Checkout Backdrop Bytes"))
	static void SetAndroidCheckoutBackdropBytes(const TArray<uint8>& ImageBytes);

	/** (Android) Drops a backdrop that was set for a card that never opened. No effect on iOS. */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Clear Android Checkout Backdrop"))
	static void ClearAndroidCheckoutBackdrop();

	/**
	 * (Android) Captures the game viewport after the current frame, compresses it to JPEG and returns the bytes through
	 * the delegate on the game thread (empty on failure). In Widget Blueprints prefer the latent node.
	 */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Capture Viewport For Android Checkout Backdrop (Delegate)", WorldContext = "WorldContextObject"))
	static void CaptureViewportForAndroidCheckoutBackdrop(UObject* WorldContextObject, FOnStashViewportCaptureComplete OnComplete);

	/**
	 * (Android) Latent node: captures the game viewport after the current frame and outputs JPEG bytes on Completed
	 * (empty on failure). Wire Completed > set Android Checkout Backdrop on the card config > Open Card With Config.
	 */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Capture Viewport For Android Checkout Backdrop", WorldContext = "WorldContextObject", Latent, LatentInfo = "LatentInfo"))
	static void CaptureViewportForAndroidCheckoutBackdropLatent(UObject* WorldContextObject, TArray<uint8>& OutImageBytes, FLatentActionInfo LatentInfo);

	// ========================================================================
	// Events
	// ========================================================================

	/**
	 * Returns the Stash Subsystem, which carries the events (On Payment Success, On Card Dismissed, ...).
	 * In Blueprint, bind with Assign or Bind Event on the returned object.
	 * @return The subsystem, or null without a game world (for example in the editor outside Play In Editor).
	 */
	UFUNCTION(BlueprintPure, Category = "Stash", meta = (DisplayName = "Get Stash Subsystem", WorldContext = "WorldContextObject"))
	static UStashSubsystem* GetStashSubsystem(UObject* WorldContextObject);

	// ========================================================================
	// Removed in 3.0.0 (Stash Native 3 has no counterpart)
	// ========================================================================

	/** Removed in 3.0.0. Opens a checkout card with the native defaults. */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Open Modal", DeprecatedFunction, DeprecationMessage = "Stash Native 3 has no modal. This node now opens a checkout card; use Open Card."))
	static void OpenModal(const FString& URL);

	/** Removed in 3.0.0. Opens a checkout card; only bAllowDismiss carries over. */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Open Modal With Config", DeprecatedFunction, DeprecationMessage = "Stash Native 3 has no modal. This node now opens a checkout card; use Open Card With Config."))
	static void OpenModalWithConfig(const FString& URL, const FStashModalConfig& Config);

	/** Removed in 3.0.0. */
	UFUNCTION(BlueprintPure, Category = "Stash", meta = (DisplayName = "Make Stash Modal Config", DeprecatedFunction, DeprecationMessage = "Stash Native 3 has no modal. Use Make Stash Card Config and Open Card With Config."))
	static FStashModalConfig MakeStashModalConfig(bool bAllowDismiss = true);

	/** Removed in 3.0.0. Does nothing: Stash Native 3 presents portrait checkout without rotating the game. */
	UFUNCTION(BlueprintCallable, Category = "Stash", meta = (DisplayName = "Set Landscape Lock When Card Closed", DeprecatedFunction, DeprecationMessage = "No longer needed: the game keeps its orientation. For portrait checkout set Orientation Preference to Portrait on the card config."))
	static void SetLandscapeLockWhenCardClosed(bool bEnable);

	// ========================================================================
	// Internal: called by the platform bridges (StashHelper.java, StashIOSBridge.mm) on any thread
	// ========================================================================
	static void HandlePaymentSuccess(const FString& Order);
	static void HandlePaymentFailure();
	static void HandleCardDismissed();
	static void HandlePageLoaded(float LoadTimeMs);
	static void HandleNetworkError();
	static void HandleExternalPayment(const FString& URL);
	static void HandleBrowserDismissed();
	static void HandleQrCodeScanned(const FString& Content);
	static void HandleScannerDismissed();
	static void HandleScannerError(EStashScannerError Error, const FString& Message);

#if WITH_EDITOR
	/** Pins the PIE world for editor preview callbacks (GetCurrentPlayWorld is unreliable from the preview web view). */
	static void SetEditorPreviewCallbackWorld(UWorld* World);
	static void ClearEditorPreviewCallbackWorld();
#endif
};

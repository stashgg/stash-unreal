// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Editor preview session and bridge implementation (Stash Native 3.1.0)

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "StashEditorPreviewBridge.h"
#include "StashEditorSettings.h"

/** State of the one preview presentation (card, scanner or browser), plus device-scoped settings. */
struct FStashPreviewSession
{
	bool bIsOpen = false;
	/** Increments with every new presentation so panels can reset per-presentation view state. */
	uint32 Serial = 0;
	EStashPreviewPresentationMode PresentationMode = EStashPreviewPresentationMode::Card;
	/** Card page or standalone browser URL. */
	FString CurrentUrl;
	FStashCardConfig CardConfig;
	/** window.stash_sdk.lock(): blocks user dismissal and window.close(); Is Purchase Processing reports it. */
	bool bLocked = false;
	/** Browser that checkout opened over the card with externalBrowser(url, {keepOpen: true}). */
	bool bOverlayBrowserOpen = false;
	FString OverlayBrowserUrl;
	FStashScannerConfig ScannerConfig;
	/** Simulated scan accepted: the scanner shows its Connected text until it closes. */
	bool bScannerConnected = false;
	bool bScannerCameraDenied = false;
	/** A simulated scan was not a linking code: the scanner shows its Invalid Code Text for a moment and stays open. */
	bool bScannerInvalidCode = false;
	double LoadStartSeconds = 0.0;
	bool bPageLoadedFired = false;

	/** Platform of the selected preview device; drives Close Browser, the back button and keep-alive. */
	EStashPreviewPlatform ActivePlatform = EStashPreviewPlatform::iOS;
	/** Simulated soft keyboard (driven by checkout page focus events or the manual toggle). */
	bool bKeyboardVisible = false;
	FString KeyboardInputType;
	bool bKeepAliveEnabled = false;
	FStashKeepAliveConfig KeepAliveConfig;
	/** Android backdrop for the next portrait card; the card consumes it. */
	TArray<uint8> BackdropBytes;

	bool IsCardOpen() const { return bIsOpen && PresentationMode == EStashPreviewPresentationMode::Card; }
	bool IsScannerOpen() const { return bIsOpen && PresentationMode == EStashPreviewPresentationMode::Scanner; }
	/** A browser is on screen: the standalone browser, or the keepOpen browser over the card. */
	bool IsBrowserSurfaceOpen() const
	{
		return bIsOpen && (PresentationMode == EStashPreviewPresentationMode::Browser || bOverlayBrowserOpen);
	}
	bool WantsPortraitCard() const
	{
		return IsCardOpen() && CardConfig.OrientationPreference == EStashOrientationPreference::Portrait;
	}
	/** The player can close the card or scanner (drag, outside tap, Android Back). */
	bool AllowsUserDismiss() const
	{
		return IsScannerOpen() || (IsCardOpen() && CardConfig.bAllowDismiss && !bLocked);
	}
};

class SStashPreviewPanel;

/**
 * Editor-only service: owns the preview session, implements the runtime bridge, and hosts the preview
 * panels. Game thread only; events reach the game through UStashBlueprint::Handle*.
 */
class FStashEditorPreviewService : public IStashEditorPreviewBridge, public TSharedFromThis<FStashEditorPreviewService>
{
public:
	static TSharedRef<FStashEditorPreviewService> Get();

	FStashEditorPreviewService() = default;

	// IStashEditorPreviewBridge
	virtual bool IsAvailable() const override;
	virtual bool OpenCard(const FString& URL, const FStashCardConfig& Config) override;
	virtual bool OpenBrowser(const FString& URL) override;
	virtual bool OpenScanner(const FStashScannerConfig& Config) override;
	virtual bool CloseBrowser() override;
	virtual bool DismissBrowser() override;
	virtual bool Dismiss() override;
	virtual bool ResetPresentationState() override;
	virtual bool IsCurrentlyPresented() const override;
	virtual bool IsPurchaseProcessing() const override;
	virtual void SetAndroidKeepAliveEnabled(bool bEnabled) override;
	virtual void SetAndroidKeepAliveConfig(const FStashKeepAliveConfig& Config) override;
	virtual void SetAndroidCheckoutBackdropBytes(const TArray<uint8>& ImageBytes) override;
	virtual void ClearAndroidCheckoutBackdrop() override;

	void RegisterPreviewPanel(const TSharedPtr<SStashPreviewPanel>& Panel);
	void UnregisterPreviewPanel(const TSharedPtr<SStashPreviewPanel>& Panel);
	const FStashPreviewSession& GetSession() const { return Session; }

	/** Drops repeated deliveries of one page call and handles the rest on a later game-thread tick. */
	bool DispatchPreviewCallbackUrl(const FString& Url);
	void NotifyLoadStarted();
	void NotifyLoadCompleted();
	/** Load failure or the 15-second load timeout: closes the card and fires On Network Error. */
	void NotifyLoadFailed();

	/** Panel writes through the platform of the selected device preset. */
	void SetActivePlatform(EStashPreviewPlatform Platform);
	/** Panel writes through the selected device's mobile emulation params; the CEF request-context delegate reads these. */
	void SetPreviewDeviceEmulation(const FString& UserAgent, bool bMobile, const FString& PlatformHint);
	const FString& GetPreviewUserAgent() const { return PreviewUserAgent; }
	bool IsPreviewMobile() const { return bPreviewMobile; }
	const FString& GetPreviewPlatformHint() const { return PreviewPlatformHint; }
	void SetKeyboardVisible(bool bVisible, const FString& InputType);

	/** Player dismissal of the card or scanner (drag, outside tap, panel button). Ignored when not allowed. */
	void HandleUserDismiss();
	/** Simulated Android back: hides the keyboard first, then closes the browser, scanner or card. */
	void HandleAndroidBack();
	/** The browser's Done or close button. */
	void HandleBrowserCloseButton();

	// Page events, from the injected window.stash_sdk or the panel's simulate buttons.
	void HandlePaymentSuccess(const FString& Order);
	void HandlePaymentFailure();
	void SetLocked(bool bLocked);
	void SimulateNetworkError();
	void SimulateQrCodeScan(const FString& Content);
	void SimulateCameraPermissionDenied();

	void EnsurePreviewTabOpen();
	/** Pure predicate: preview is enabled in settings and a WebBrowser module is available in this build. Warns once. */
	bool IsPreviewEnabled() const;
	/** Clears transient state (lock, keyboard) without ending the session. Used on Begin PIE. */
	void ResetTransientSessionState();
	void RefreshAllPanels();

private:
	void HandleCallback(const FString& Path, const FString& Query);
	void HandlePageClose();
	void HandleExternalBrowser(const FString& Url, bool bKeepOpen);
	void HandleOpenLink(const FString& Url);
	void SetCardExpanded(bool bExpanded);
	/** Loads the WebBrowser module on demand. */
	void EnsureWebBrowserLoaded();
	/** Starts a presentation. Ignored, with a log line, while another one is open. */
	bool BeginSession(EStashPreviewPresentationMode Mode, const FString& Url, const TCHAR* Caller);
	/** Closes the presentation, runs Notify (the Handle* calls), then releases the pinned callback world. */
	void EndSession(TFunctionRef<void()> Notify);
	void EndSessionSilently();
	void CloseSessionState();
	/** Clears the PIE world pinned for callbacks once the queued events have run, unless a new presentation pinned it again. */
	void ReleaseCallbackWorldWhenIdle();
	/** Cancels the Connected and invalid code timers. */
	void CancelScannerTimer();
	void CancelScannerInvalidCodeTimer();
	FString NormalizeUrl(const FString& URL) const;

	FStashPreviewSession Session;
	TArray<TWeakPtr<SStashPreviewPanel>> PreviewPanels;
	/** Call ids already handled in the current presentation; each page call arrives on up to three channels. */
	TSet<FString> DispatchedCallbackIds;
	FTSTicker::FDelegateHandle ScannerTimerHandle;
	FTSTicker::FDelegateHandle ScannerInvalidCodeTimerHandle;

	/** Mobile emulation for the CEF webview, device-scoped, read by the request-context header injector. */
	FString PreviewUserAgent;
	bool bPreviewMobile = true;
	FString PreviewPlatformHint = TEXT("iOS");
};

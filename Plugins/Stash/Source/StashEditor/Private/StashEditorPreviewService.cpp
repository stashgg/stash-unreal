// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Editor preview session and bridge implementation (Stash Native 3.1.0)

#include "StashEditorPreviewService.h"
#include "SStashPreviewPanel.h"
#include "StashEditorPreviewTab.h"
#include "StashPreviewCallbackUrl.h"
#include "StashPreviewLinkingCode.h"
#include "StashEditorLog.h"
#include "StashBlueprint.h"
#include "StashEditorSettings.h"
#include "HAL/PlatformProcess.h"
#include "Misc/App.h"
#include "Async/Async.h"
#include "Modules/ModuleManager.h"

namespace
{
	/** Scanner shows its Connected text this long before it closes and reports the scan. */
	constexpr float ScannerConnectedSeconds = 0.8f;
	/** Native shows the invalid code text until no invalid code has been read for 2.5 seconds. */
	constexpr float ScannerInvalidCodeSeconds = 2.5f;

	bool IsWebUrl(const FString& Url)
	{
		return Url.StartsWith(TEXT("http://"), ESearchCase::IgnoreCase)
			|| Url.StartsWith(TEXT("https://"), ESearchCase::IgnoreCase);
	}
}

TSharedRef<FStashEditorPreviewService> FStashEditorPreviewService::Get()
{
	static TSharedRef<FStashEditorPreviewService> Instance = MakeShared<FStashEditorPreviewService>();
	return Instance;
}

bool FStashEditorPreviewService::IsPreviewEnabled() const
{
	const UStashEditorSettings* Settings = GetDefault<UStashEditorSettings>();
	if (!Settings || !Settings->bEnableEditorPreview)
	{
		return false;
	}
#if !STASH_HAS_WEBBROWSER
	static bool bWarnedNoWebBrowser = false;
	if (!bWarnedNoWebBrowser)
	{
		bWarnedNoWebBrowser = true;
		UE_LOG(LogStashEditor, Warning, TEXT("[StashPreview] Web Browser engine plugin is not installed in this Unreal build. Enable it under Edit → Plugins → Web Browser if available, then rebuild."));
	}
	return false;
#else
	if (!FModuleManager::Get().IsModuleLoaded(TEXT("WebBrowser")) && !FModuleManager::Get().ModuleExists(TEXT("WebBrowser")))
	{
		static bool bWarnedNoModule = false;
		if (!bWarnedNoModule)
		{
			bWarnedNoModule = true;
			UE_LOG(LogStashEditor, Warning, TEXT("[StashPreview] WebBrowser module not found. Enable Edit → Plugins → Web Browser and restart the editor."));
		}
		return false;
	}
	return true;
#endif
}

void FStashEditorPreviewService::EnsureWebBrowserLoaded()
{
#if STASH_HAS_WEBBROWSER
	if (!FModuleManager::Get().IsModuleLoaded(TEXT("WebBrowser")) && FModuleManager::Get().ModuleExists(TEXT("WebBrowser")))
	{
		FModuleManager::Get().LoadModule(TEXT("WebBrowser"));
	}
#endif
}

bool FStashEditorPreviewService::IsAvailable() const
{
	return IsPreviewEnabled();
}

FString FStashEditorPreviewService::NormalizeUrl(const FString& URL) const
{
	if (URL.IsEmpty())
	{
		return FString();
	}
	if (IsWebUrl(URL))
	{
		return URL;
	}
	return FString(TEXT("https://")) + URL;
}

// ---------------------------------------------------------------------------------------------------
// Session lifecycle
// ---------------------------------------------------------------------------------------------------

bool FStashEditorPreviewService::BeginSession(EStashPreviewPresentationMode Mode, const FString& Url, const TCHAR* Caller)
{
	if (Session.bIsOpen)
	{
		// Native presents one card, scanner or browser at a time and ignores busy opens.
		UE_LOG(LogStashEditor, Warning, TEXT("[StashPreview] %s ignored: a Stash presentation is already open."), Caller);
		return false;
	}
	EnsureWebBrowserLoaded();
	Session.bIsOpen = true;
	++Session.Serial;
	Session.PresentationMode = Mode;
	Session.CurrentUrl = Url;
	Session.bLocked = false;
	Session.bOverlayBrowserOpen = false;
	Session.OverlayBrowserUrl.Reset();
	Session.bScannerConnected = false;
	Session.bScannerCameraDenied = false;
	Session.bScannerInvalidCode = false;
	Session.bKeyboardVisible = false;
	Session.KeyboardInputType.Reset();
	Session.LoadStartSeconds = FApp::GetCurrentTime();
	Session.bPageLoadedFired = false;
	DispatchedCallbackIds.Reset();
	return true;
}

void FStashEditorPreviewService::CloseSessionState()
{
	if (!Session.bIsOpen)
	{
		return;
	}
	if (Session.PresentationMode == EStashPreviewPresentationMode::Card)
	{
		Session.BackdropBytes.Reset();
	}
	CancelScannerTimer();
	Session.bIsOpen = false;
	Session.bLocked = false;
	Session.bOverlayBrowserOpen = false;
	Session.OverlayBrowserUrl.Reset();
	Session.bScannerConnected = false;
	Session.bScannerCameraDenied = false;
	Session.bScannerInvalidCode = false;
	Session.bKeyboardVisible = false;
	Session.KeyboardInputType.Reset();
	RefreshAllPanels();
}

void FStashEditorPreviewService::EndSession(TFunctionRef<void()> Notify)
{
	if (!Session.bIsOpen)
	{
		return;
	}
	// Native closes the presentation before the callback, so the game can open the next one from it.
	CloseSessionState();
	Notify();
	ReleaseCallbackWorldWhenIdle();
}

void FStashEditorPreviewService::EndSessionSilently()
{
	EndSession([]() {});
}

void FStashEditorPreviewService::ReleaseCallbackWorldWhenIdle()
{
	// Deferred on purpose: Handle* queue their broadcasts on the game thread, and those must still find the
	// pinned PIE world. A broadcast that opens the next presentation pins the world again, so keep it then.
	TWeakPtr<FStashEditorPreviewService> WeakThis = AsShared();
	AsyncTask(ENamedThreads::GameThread, [WeakThis]()
	{
		const TSharedPtr<FStashEditorPreviewService> This = WeakThis.Pin();
		if (!This.IsValid() || !This->Session.bIsOpen)
		{
			UStashBlueprint::ClearEditorPreviewCallbackWorld();
		}
	});
}

void FStashEditorPreviewService::ResetTransientSessionState()
{
	Session.bLocked = false;
	Session.bKeyboardVisible = false;
	Session.KeyboardInputType.Reset();
	RefreshAllPanels();
}

void FStashEditorPreviewService::CancelScannerTimer()
{
	if (ScannerTimerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(ScannerTimerHandle);
		ScannerTimerHandle.Reset();
	}
	CancelScannerInvalidCodeTimer();
}

void FStashEditorPreviewService::CancelScannerInvalidCodeTimer()
{
	if (ScannerInvalidCodeTimerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(ScannerInvalidCodeTimerHandle);
		ScannerInvalidCodeTimerHandle.Reset();
	}
}

// ---------------------------------------------------------------------------------------------------
// IStashEditorPreviewBridge
// ---------------------------------------------------------------------------------------------------

bool FStashEditorPreviewService::OpenCard(const FString& URL, const FStashCardConfig& Config)
{
	if (!IsPreviewEnabled())
	{
		return false;
	}
	const FString Normalized = NormalizeUrl(URL);
	if (Normalized.IsEmpty())
	{
		return false;
	}
	// A busy open is handled (ignored), so the runtime does not log the unsupported-platform warning.
	if (BeginSession(EStashPreviewPresentationMode::Card, Normalized, TEXT("OpenCard")))
	{
		Session.CardConfig = Config;
		if (Config.AndroidCheckoutBackdrop.Num() > 0)
		{
			Session.BackdropBytes = Config.AndroidCheckoutBackdrop;
		}
		EnsurePreviewTabOpen();
		RefreshAllPanels();
		UE_LOG(LogStashEditor, Log, TEXT("[StashPreview] Card opened (URL length %d)"), Normalized.Len());
	}
	return true;
}

bool FStashEditorPreviewService::OpenBrowser(const FString& URL)
{
	const FString Normalized = NormalizeUrl(URL);
	if (Normalized.IsEmpty())
	{
		return false;
	}
	const UStashEditorSettings* Settings = GetDefault<UStashEditorSettings>();
	if (Settings && !Settings->bOpenBrowserInPreviewPanel)
	{
		FPlatformProcess::LaunchURL(*Normalized, nullptr, nullptr);
		UE_LOG(LogStashEditor, Log, TEXT("[StashPreview] OpenBrowser opened the OS browser; no On Browser Dismissed follows (URL length %d)"), Normalized.Len());
		return true;
	}
	if (!IsPreviewEnabled())
	{
		return false;
	}
	if (BeginSession(EStashPreviewPresentationMode::Browser, Normalized, TEXT("OpenBrowser")))
	{
		EnsurePreviewTabOpen();
		RefreshAllPanels();
		UE_LOG(LogStashEditor, Log, TEXT("[StashPreview] Browser opened (URL length %d)"), Normalized.Len());
	}
	return true;
}

bool FStashEditorPreviewService::OpenScanner(const FStashScannerConfig& Config)
{
	if (!IsPreviewEnabled())
	{
		return false;
	}
	if (BeginSession(EStashPreviewPresentationMode::Scanner, FString(), TEXT("OpenScanner")))
	{
		Session.ScannerConfig = Config;
		EnsurePreviewTabOpen();
		RefreshAllPanels();
		UE_LOG(LogStashEditor, Log, TEXT("[StashPreview] Scanner opened"));
	}
	return true;
}

bool FStashEditorPreviewService::CloseBrowser()
{
	if (Session.IsCardOpen() && Session.bOverlayBrowserOpen)
	{
		// A keepOpen browser closes back to the card without an event, on both platforms.
		Session.bOverlayBrowserOpen = false;
		Session.OverlayBrowserUrl.Reset();
		RefreshAllPanels();
		return true;
	}
	if (!Session.bIsOpen || Session.PresentationMode != EStashPreviewPresentationMode::Browser)
	{
		return false;
	}
	if (Session.ActivePlatform == EStashPreviewPlatform::Android)
	{
		UE_LOG(LogStashEditor, Warning, TEXT("[StashPreview] CloseBrowser has no effect on Android: Chrome Custom Tabs cannot be closed by the app. Use Back or the browser's close button."));
		return true;
	}
	EndSession([]() { UStashBlueprint::HandleBrowserDismissed(); });
	return true;
}

bool FStashEditorPreviewService::DismissBrowser()
{
	if (Session.ActivePlatform == EStashPreviewPlatform::Android)
	{
		// iOS-only API.
		return false;
	}
	if (Session.IsCardOpen() && Session.bOverlayBrowserOpen)
	{
		Session.bOverlayBrowserOpen = false;
		Session.OverlayBrowserUrl.Reset();
		RefreshAllPanels();
		return true;
	}
	if (!Session.bIsOpen || Session.PresentationMode != EStashPreviewPresentationMode::Browser)
	{
		return false;
	}
	EndSessionSilently();
	return true;
}

bool FStashEditorPreviewService::Dismiss()
{
	// Works while locked: only the player is blocked from closing a processing card.
	if (Session.IsCardOpen())
	{
		EndSession([]() { UStashBlueprint::HandleCardDismissed(); });
		return true;
	}
	if (Session.IsScannerOpen())
	{
		EndSession([]() { UStashBlueprint::HandleScannerDismissed(); });
		return true;
	}
	// On iOS, Safari from Open Browser is the SDK's session too, and dismiss closes it.
	if (Session.bIsOpen && Session.PresentationMode == EStashPreviewPresentationMode::Browser
		&& Session.ActivePlatform == EStashPreviewPlatform::iOS)
	{
		EndSession([]() { UStashBlueprint::HandleBrowserDismissed(); });
		return true;
	}
	return false;
}

bool FStashEditorPreviewService::ResetPresentationState()
{
	if (!Session.bIsOpen)
	{
		return false;
	}
	EndSessionSilently();
	return true;
}

bool FStashEditorPreviewService::IsCurrentlyPresented() const
{
	if (Session.IsCardOpen() || Session.IsScannerOpen())
	{
		return true;
	}
	// A standalone browser counts on iOS (Safari is presented by the SDK) and not on Android (Custom Tabs).
	return Session.bIsOpen
		&& Session.PresentationMode == EStashPreviewPresentationMode::Browser
		&& Session.ActivePlatform == EStashPreviewPlatform::iOS;
}

bool FStashEditorPreviewService::IsPurchaseProcessing() const
{
	return Session.IsCardOpen() && Session.bLocked;
}

void FStashEditorPreviewService::SetAndroidKeepAliveEnabled(bool bEnabled)
{
	Session.bKeepAliveEnabled = bEnabled;
	UE_LOG(LogStashEditor, Log, TEXT("[StashPreview] SetAndroidKeepAliveEnabled: %d (shown as a notification on Android presets while a browser is open)"), bEnabled ? 1 : 0);
	RefreshAllPanels();
}

void FStashEditorPreviewService::SetAndroidKeepAliveConfig(const FStashKeepAliveConfig& Config)
{
	Session.KeepAliveConfig = Config;
	UE_LOG(LogStashEditor, Log, TEXT("[StashPreview] SetAndroidKeepAliveConfig: title=%s"), *Config.NotificationTitle);
	RefreshAllPanels();
}

void FStashEditorPreviewService::SetAndroidCheckoutBackdropBytes(const TArray<uint8>& ImageBytes)
{
	Session.BackdropBytes = ImageBytes;
	UE_LOG(LogStashEditor, Log, TEXT("[StashPreview] SetAndroidCheckoutBackdropBytes: %d bytes"), ImageBytes.Num());
	RefreshAllPanels();
}

void FStashEditorPreviewService::ClearAndroidCheckoutBackdrop()
{
	Session.BackdropBytes.Reset();
	UE_LOG(LogStashEditor, Log, TEXT("[StashPreview] ClearAndroidCheckoutBackdrop"));
	RefreshAllPanels();
}

// ---------------------------------------------------------------------------------------------------
// Device and panel plumbing
// ---------------------------------------------------------------------------------------------------

void FStashEditorPreviewService::SetActivePlatform(EStashPreviewPlatform Platform)
{
	if (Session.ActivePlatform != Platform)
	{
		Session.ActivePlatform = Platform;
		RefreshAllPanels();
	}
}

void FStashEditorPreviewService::SetPreviewDeviceEmulation(const FString& UserAgent, bool bMobile, const FString& PlatformHint)
{
	PreviewUserAgent = UserAgent;
	bPreviewMobile = bMobile;
	PreviewPlatformHint = PlatformHint;
}

void FStashEditorPreviewService::SetKeyboardVisible(bool bVisible, const FString& InputType)
{
	if (Session.bKeyboardVisible == bVisible && Session.KeyboardInputType == InputType)
	{
		return;
	}
	Session.bKeyboardVisible = bVisible;
	Session.KeyboardInputType = bVisible ? InputType : FString();
	RefreshAllPanels();
}

void FStashEditorPreviewService::RegisterPreviewPanel(const TSharedPtr<SStashPreviewPanel>& Panel)
{
	if (Panel.IsValid())
	{
		PreviewPanels.AddUnique(Panel);
	}
}

void FStashEditorPreviewService::UnregisterPreviewPanel(const TSharedPtr<SStashPreviewPanel>& Panel)
{
	PreviewPanels.RemoveAll([&Panel](const TWeakPtr<SStashPreviewPanel>& Weak)
	{
		return !Weak.IsValid() || Weak.Pin() == Panel;
	});
}

void FStashEditorPreviewService::RefreshAllPanels()
{
	PreviewPanels.RemoveAll([](const TWeakPtr<SStashPreviewPanel>& Weak) { return !Weak.IsValid(); });
	for (const TWeakPtr<SStashPreviewPanel>& Weak : PreviewPanels)
	{
		if (TSharedPtr<SStashPreviewPanel> Panel = Weak.Pin())
		{
			Panel->RefreshFromSession();
		}
	}
}

void FStashEditorPreviewService::EnsurePreviewTabOpen()
{
	const UStashEditorSettings* Settings = GetDefault<UStashEditorSettings>();
	if (Settings && Settings->bAutoOpenPreviewTab)
	{
		FStashEditorPreviewTab::OpenPreviewTab();
	}
}

// ---------------------------------------------------------------------------------------------------
// Player input
// ---------------------------------------------------------------------------------------------------

void FStashEditorPreviewService::HandleUserDismiss()
{
	if (!Session.AllowsUserDismiss())
	{
		UE_LOG(LogStashEditor, Log, TEXT("[StashPreview] Dismiss ignored: %s"),
			Session.bLocked ? TEXT("the page locked the card") : TEXT("Allow Dismiss is off or nothing is open"));
		return;
	}
	Dismiss();
}

void FStashEditorPreviewService::HandleAndroidBack()
{
	if (!Session.bIsOpen)
	{
		return;
	}
	if (Session.bKeyboardVisible)
	{
		SetKeyboardVisible(false, FString());
		return;
	}
	if (Session.IsBrowserSurfaceOpen())
	{
		HandleBrowserCloseButton();
		return;
	}
	HandleUserDismiss();
}

void FStashEditorPreviewService::HandleBrowserCloseButton()
{
	if (Session.IsCardOpen() && Session.bOverlayBrowserOpen)
	{
		Session.bOverlayBrowserOpen = false;
		Session.OverlayBrowserUrl.Reset();
		RefreshAllPanels();
		return;
	}
	if (Session.bIsOpen && Session.PresentationMode == EStashPreviewPresentationMode::Browser)
	{
		EndSession([]() { UStashBlueprint::HandleBrowserDismissed(); });
	}
}

// ---------------------------------------------------------------------------------------------------
// Page events
// ---------------------------------------------------------------------------------------------------

bool FStashEditorPreviewService::DispatchPreviewCallbackUrl(const FString& Url)
{
	FString Path;
	FString Query;
	if (!StashPreviewCallbackUrl::ParsePreviewCallbackUrl(Url, Path, Query))
	{
		return false;
	}
	const FString CallId = StashPreviewCallbackUrl::GetQueryParam(Query, TEXT("id"));
	if (!CallId.IsEmpty())
	{
		bool bAlreadyHandled = false;
		DispatchedCallbackIds.Add(CallId, &bAlreadyHandled);
		if (bAlreadyHandled)
		{
			return false;
		}
	}

	if (!StashPreviewCallbackUrl::IsPassiveCallbackPath(Path))
	{
		UE_LOG(LogStashEditor, Log, TEXT("[StashPreview] Page call: %s"), *Path);
	}
	// Handled on a later tick: the page calls arrive inside CEF callbacks of the web view that a closing
	// card destroys. Game-thread tasks keep their order.
	TWeakPtr<FStashEditorPreviewService> WeakThis = AsShared();
	AsyncTask(ENamedThreads::GameThread, [WeakThis, Path, Query]()
	{
		if (const TSharedPtr<FStashEditorPreviewService> This = WeakThis.Pin())
		{
			This->HandleCallback(Path, Query);
		}
	});
	return true;
}

void FStashEditorPreviewService::HandleCallback(const FString& Path, const FString& Query)
{
	if (Path == TEXT("keyboardShow"))
	{
		SetKeyboardVisible(true, StashPreviewCallbackUrl::GetQueryParam(Query, TEXT("type")));
		return;
	}
	if (Path == TEXT("keyboardHide"))
	{
		SetKeyboardVisible(false, FString());
		return;
	}
	// The bridge exists only in the card page; late calls after the card closed are dropped.
	if (!Session.IsCardOpen())
	{
		return;
	}
	if (Path == TEXT("paymentSuccess"))
	{
		HandlePaymentSuccess(StashPreviewCallbackUrl::GetQueryParam(Query, TEXT("order")));
	}
	else if (Path == TEXT("paymentFailure"))
	{
		HandlePaymentFailure();
	}
	else if (Path == TEXT("lock"))
	{
		SetLocked(true);
	}
	else if (Path == TEXT("unlock"))
	{
		SetLocked(false);
	}
	else if (Path == TEXT("expand"))
	{
		SetCardExpanded(true);
	}
	else if (Path == TEXT("collapse"))
	{
		SetCardExpanded(false);
	}
	else if (Path == TEXT("externalBrowser"))
	{
		HandleExternalBrowser(
			StashPreviewCallbackUrl::GetQueryParam(Query, TEXT("url")),
			StashPreviewCallbackUrl::GetQueryParam(Query, TEXT("keepOpen")) == TEXT("1"));
	}
	else if (Path == TEXT("openLink"))
	{
		HandleOpenLink(StashPreviewCallbackUrl::GetQueryParam(Query, TEXT("url")));
	}
	else if (Path == TEXT("close"))
	{
		HandlePageClose();
	}
	else
	{
		UE_LOG(LogStashEditor, Warning, TEXT("[StashPreview] Unknown page call: %s"), *Path);
	}
}

void FStashEditorPreviewService::HandlePaymentSuccess(const FString& Order)
{
	if (!Session.IsCardOpen())
	{
		return;
	}
	if (Session.CardConfig.bAutoClose)
	{
		EndSession([Order]() { UStashBlueprint::HandlePaymentSuccess(Order); });
		return;
	}
	UStashBlueprint::HandlePaymentSuccess(Order);
}

void FStashEditorPreviewService::HandlePaymentFailure()
{
	if (!Session.IsCardOpen())
	{
		return;
	}
	if (Session.CardConfig.bAutoClose)
	{
		EndSession([]() { UStashBlueprint::HandlePaymentFailure(); });
		return;
	}
	UStashBlueprint::HandlePaymentFailure();
}

void FStashEditorPreviewService::SetLocked(bool bLocked)
{
	if (!Session.IsCardOpen() || Session.bLocked == bLocked)
	{
		return;
	}
	Session.bLocked = bLocked;
	RefreshAllPanels();
}

void FStashEditorPreviewService::HandlePageClose()
{
	// window.close() is independent of Allow Dismiss, but a locked card ignores it.
	if (!Session.IsCardOpen() || Session.bLocked)
	{
		return;
	}
	EndSession([]() { UStashBlueprint::HandleCardDismissed(); });
}

void FStashEditorPreviewService::SetCardExpanded(bool bExpanded)
{
	PreviewPanels.RemoveAll([](const TWeakPtr<SStashPreviewPanel>& Weak) { return !Weak.IsValid(); });
	for (const TWeakPtr<SStashPreviewPanel>& Weak : PreviewPanels)
	{
		if (TSharedPtr<SStashPreviewPanel> Panel = Weak.Pin())
		{
			Panel->SetCardExpanded(bExpanded);
		}
	}
}

void FStashEditorPreviewService::HandleExternalBrowser(const FString& Url, bool bKeepOpen)
{
	if (!Session.IsCardOpen() || !IsWebUrl(Url))
	{
		return;
	}
	if (bKeepOpen)
	{
		// The browser opens over the card, which stays; closing it fires nothing.
		Session.bOverlayBrowserOpen = true;
		Session.OverlayBrowserUrl = Url;
		RefreshAllPanels();
		UStashBlueprint::HandleExternalPayment(Url);
		return;
	}

	const UStashEditorSettings* Settings = GetDefault<UStashEditorSettings>();
	if (Settings && !Settings->bOpenBrowserInPreviewPanel)
	{
		FPlatformProcess::LaunchURL(*Url, nullptr, nullptr);
		EndSession([Url]() { UStashBlueprint::HandleExternalPayment(Url); });
		return;
	}
	// The card closes without On Card Dismissed and the presentation continues as the browser,
	// which fires On Browser Dismissed when it closes.
	Session.BackdropBytes.Reset();
	Session.PresentationMode = EStashPreviewPresentationMode::Browser;
	Session.CurrentUrl = Url;
	Session.bOverlayBrowserOpen = false;
	Session.OverlayBrowserUrl.Reset();
	Session.bLocked = false;
	Session.bKeyboardVisible = false;
	Session.KeyboardInputType.Reset();
	RefreshAllPanels();
	UStashBlueprint::HandleExternalPayment(Url);
}

void FStashEditorPreviewService::HandleOpenLink(const FString& Url)
{
	if (!IsWebUrl(Url))
	{
		return;
	}
	FPlatformProcess::LaunchURL(*Url, nullptr, nullptr);
}

void FStashEditorPreviewService::NotifyLoadStarted()
{
	Session.LoadStartSeconds = FApp::GetCurrentTime();
	Session.bPageLoadedFired = false;
}

void FStashEditorPreviewService::NotifyLoadCompleted()
{
	if (Session.bPageLoadedFired || !Session.IsCardOpen())
	{
		return;
	}
	Session.bPageLoadedFired = true;
	const float LoadTimeMs = static_cast<float>((FApp::GetCurrentTime() - Session.LoadStartSeconds) * 1000.0);
	UStashBlueprint::HandlePageLoaded(LoadTimeMs);
}

void FStashEditorPreviewService::NotifyLoadFailed()
{
	if (!Session.IsCardOpen())
	{
		return;
	}
	EndSession([]() { UStashBlueprint::HandleNetworkError(); });
}

void FStashEditorPreviewService::SimulateNetworkError()
{
	NotifyLoadFailed();
}

void FStashEditorPreviewService::SimulateQrCodeScan(const FString& Content)
{
	if (!Session.IsScannerOpen() || Session.bScannerConnected)
	{
		return;
	}
	TWeakPtr<FStashEditorPreviewService> WeakThis = AsShared();
	FString Code;
	if (!StashPreviewLinkingCode::FromContent(Content, Code))
	{
		// Native keeps scanning and fires nothing for QR codes that are not linking codes.
		Session.bScannerInvalidCode = true;
		RefreshAllPanels();
		CancelScannerInvalidCodeTimer();
		ScannerInvalidCodeTimerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
			[WeakThis](float)
			{
				const TSharedPtr<FStashEditorPreviewService> This = WeakThis.Pin();
				if (This.IsValid())
				{
					This->ScannerInvalidCodeTimerHandle.Reset();
					This->Session.bScannerInvalidCode = false;
					This->RefreshAllPanels();
				}
				return false;
			}), ScannerInvalidCodeSeconds);
		return;
	}
	CancelScannerInvalidCodeTimer();
	Session.bScannerInvalidCode = false;
	Session.bScannerConnected = true;
	RefreshAllPanels();
	const uint32 ScanSerial = Session.Serial;
	ScannerTimerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
		[WeakThis, ScanSerial, Code](float)
		{
			const TSharedPtr<FStashEditorPreviewService> This = WeakThis.Pin();
			if (This.IsValid())
			{
				// The ticker removes this delegate when it returns false; drop the handle first so
				// EndSession does not remove it again.
				This->ScannerTimerHandle.Reset();
				if (This->Session.IsScannerOpen() && This->Session.Serial == ScanSerial)
				{
					This->EndSession([&Code]() { UStashBlueprint::HandleQrCodeScanned(Code); });
				}
			}
			return false;
		}), ScannerConnectedSeconds);
}

void FStashEditorPreviewService::SimulateCameraPermissionDenied()
{
	if (!Session.IsScannerOpen() || Session.bScannerCameraDenied)
	{
		return;
	}
	// Reported once per scanner session; the scanner stays open.
	Session.bScannerCameraDenied = true;
	RefreshAllPanels();
	UStashBlueprint::HandleScannerError(EStashScannerError::CameraPermissionDenied, TEXT("Camera access was denied (simulated in the editor preview)."));
}

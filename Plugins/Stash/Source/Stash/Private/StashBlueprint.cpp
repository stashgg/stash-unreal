// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Blueprint API (Stash Native 3.1.0)
//
// Each call goes to the iOS bridge (StashIOSBridge.mm), the Android bridge (StashHelper.java through
// JNI), or in the editor to the Stash Preview tab. Events come back through StashBlueprintCallbacks.cpp.
// Viewport capture for the Android backdrop lives in StashAndroidBackdropCapture.cpp.

#include "StashBlueprint.h"
#include "Stash.h"
#include "StashAndroidBackdropCapture.h"

#include "Engine/Engine.h"
#include "Engine/World.h"

#if WITH_EDITOR
#include "StashEditorPreviewBridge.h"
#endif

#if PLATFORM_ANDROID
#include "Android/Utils/AndroidUtils.h"
#endif

#if PLATFORM_IOS
#include "IOS/StashIOSBridge.h"
#endif

namespace
{
#if PLATFORM_ANDROID
	constexpr const char* StashHelperClass = "com/Plugins/Stash/StashHelper";
	constexpr int32 AndroidOrientationFollowHost = 0;
	constexpr int32 AndroidOrientationPortrait = 1;

	int32 ToAndroidOrientation(EStashOrientationPreference Preference)
	{
		return Preference == EStashOrientationPreference::Portrait ? AndroidOrientationPortrait : AndroidOrientationFollowHost;
	}
#endif

#if WITH_EDITOR
	UWorld* ResolveEditorPreviewCallbackWorld()
	{
		// Pin a game world only. GWorld is the editor world when opened outside a PIE tick (editor
		// utility widget, console command); pinning it would leave callbacks without a game instance.
		if (GEngine)
		{
			if (UWorld* PlayWorld = GEngine->GetCurrentPlayWorld())
			{
				return PlayWorld;
			}
			for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
			{
				if (Ctx.World() && Ctx.WorldType == EWorldType::PIE)
				{
					return Ctx.World();
				}
			}
		}
		return (GWorld && GWorld->IsGameWorld()) ? GWorld : nullptr;
	}

	/** Opens a preview session and pins the world its events go to. False when the preview is off or busy. */
	bool TryEditorPreview(TFunctionRef<bool()> OpenFn)
	{
		UStashBlueprint::SetEditorPreviewCallbackWorld(ResolveEditorPreviewCallbackWorld());
		if (OpenFn())
		{
			return true;
		}
		UStashBlueprint::ClearEditorPreviewCallbackWorld();
		return false;
	}
#endif

	void WarnUnsupported(const TCHAR* Function)
	{
		UE_LOG(LogStash, Warning, TEXT("[Stash] %s: Stash runs on iOS and Android. In the editor, enable the Stash Preview (Project Settings > Plugins > Stash)."), Function);
	}

	/** Negative or NaN sizes reach the SDK as 0; the SDK applies its own limits beyond that. */
	FStashCardConfig SanitizeCardConfig(const FStashCardConfig& In)
	{
		FStashCardConfig Out = In;
		auto NonNegative = [](float V) { return FMath::IsNaN(V) ? 0.f : FMath::Max(V, 0.f); };
		Out.PreferredContentWidth = NonNegative(In.PreferredContentWidth);
		Out.PreferredContentHeight = NonNegative(In.PreferredContentHeight);
		Out.MaximumContentHeight = NonNegative(In.MaximumContentHeight);
		Out.EdgeMargin = NonNegative(In.EdgeMargin);
		return Out;
	}
}

// ---------------------------------------------------------------------------
// Config factories
// ---------------------------------------------------------------------------

FStashCardConfig UStashBlueprint::MakeStashCardConfig(
	EStashOrientationPreference OrientationPreference,
	float PreferredContentWidth,
	float PreferredContentHeight,
	float MaximumContentHeight,
	float EdgeMargin,
	bool bAllowDismiss,
	bool bAutoClose)
{
	FStashCardConfig Config;
	Config.OrientationPreference = OrientationPreference;
	Config.PreferredContentWidth = PreferredContentWidth;
	Config.PreferredContentHeight = PreferredContentHeight;
	Config.MaximumContentHeight = MaximumContentHeight;
	Config.EdgeMargin = EdgeMargin;
	Config.bAllowDismiss = bAllowDismiss;
	Config.bAutoClose = bAutoClose;
	return SanitizeCardConfig(Config);
}

FStashBrowserConfig UStashBlueprint::MakeStashBrowserConfig(EStashOrientationPreference OrientationPreference)
{
	FStashBrowserConfig Config;
	Config.OrientationPreference = OrientationPreference;
	return Config;
}

// InvalidCodeText comes after bShowCallout so C++ calls written for 3.0.0 keep compiling.
FStashScannerConfig UStashBlueprint::MakeStashScannerConfig(
	FString HeaderText,
	FString CalloutTitle,
	FString CalloutSubtitle,
	FString CameraUnavailableText,
	FString ConnectedText,
	bool bShowCallout,
	FString InvalidCodeText)
{
	FStashScannerConfig Config;
	Config.HeaderText = MoveTemp(HeaderText);
	Config.CalloutTitle = MoveTemp(CalloutTitle);
	Config.CalloutSubtitle = MoveTemp(CalloutSubtitle);
	Config.CameraUnavailableText = MoveTemp(CameraUnavailableText);
	Config.ConnectedText = MoveTemp(ConnectedText);
	Config.InvalidCodeText = MoveTemp(InvalidCodeText);
	Config.bShowCallout = bShowCallout;
	return Config;
}

FStashKeepAliveConfig UStashBlueprint::MakeStashKeepAliveConfig(
	FString NotificationTitle,
	FString NotificationText,
	FString NotificationIconDrawableName)
{
	FStashKeepAliveConfig Config;
	Config.NotificationTitle = MoveTemp(NotificationTitle);
	Config.NotificationText = MoveTemp(NotificationText);
	Config.NotificationIconDrawableName = MoveTemp(NotificationIconDrawableName);
	return Config;
}

// ---------------------------------------------------------------------------
// Checkout card
// ---------------------------------------------------------------------------

void UStashBlueprint::OpenCard(const FString& URL)
{
	if (URL.IsEmpty())
	{
		UE_LOG(LogStash, Warning, TEXT("[Stash] OpenCard: empty URL"));
		return;
	}
	// Checkout URLs carry session tokens; log the length only.
	UE_LOG(LogStash, Log, TEXT("[Stash] OpenCard (URL length %d)"), URL.Len());
#if PLATFORM_IOS
	StashIOS::OpenCard(URL, nullptr);
#elif PLATFORM_ANDROID
	AndroidUtils::CallJavaCode<void>(StashHelperClass, "openCard", "", true, URL);
#else
#if WITH_EDITOR
	if (TryEditorPreview([&]() { return FStashEditorPreviewBridge::TryOpenCard(URL); }))
	{
		return;
	}
#endif
	WarnUnsupported(TEXT("OpenCard"));
#endif
}

void UStashBlueprint::OpenCardWithConfig(const FString& URL, const FStashCardConfig& Config)
{
	if (URL.IsEmpty())
	{
		UE_LOG(LogStash, Warning, TEXT("[Stash] OpenCardWithConfig: empty URL"));
		return;
	}
	const FStashCardConfig Safe = SanitizeCardConfig(Config);
	UE_LOG(LogStash, Log, TEXT("[Stash] OpenCardWithConfig (URL length %d, portrait %d)"), URL.Len(),
		Safe.OrientationPreference == EStashOrientationPreference::Portrait ? 1 : 0);
#if PLATFORM_IOS
	StashIOS::OpenCard(URL, &Safe);
#elif PLATFORM_ANDROID
	// The backdrop is set in the same main-thread task as the open, so no other open can take it.
	AndroidUtils::CallJavaCode<void>(StashHelperClass, "openCardWithConfig", "", true,
		URL,
		Safe.PreferredContentWidth,
		Safe.PreferredContentHeight,
		Safe.MaximumContentHeight,
		Safe.EdgeMargin,
		Safe.bAllowDismiss,
		Safe.bAutoClose,
		ToAndroidOrientation(Safe.OrientationPreference),
		Safe.AndroidCheckoutBackdrop);
#else
#if WITH_EDITOR
	if (TryEditorPreview([&]() { return FStashEditorPreviewBridge::TryOpenCard(URL, Safe); }))
	{
		return;
	}
#endif
	WarnUnsupported(TEXT("OpenCardWithConfig"));
#endif
}

bool UStashBlueprint::IsCurrentlyPresented()
{
#if PLATFORM_IOS
	return StashIOS::IsCurrentlyPresented();
#elif PLATFORM_ANDROID
	return AndroidUtils::CallJavaCode<bool>(StashHelperClass, "isCurrentlyPresented", "", false);
#elif WITH_EDITOR
	return FStashEditorPreviewBridge::TryIsCurrentlyPresented();
#else
	return false;
#endif
}

bool UStashBlueprint::IsPurchaseProcessing()
{
#if PLATFORM_IOS
	return StashIOS::IsPurchaseProcessing();
#elif PLATFORM_ANDROID
	return AndroidUtils::CallJavaCode<bool>(StashHelperClass, "isPurchaseProcessing", "", false);
#elif WITH_EDITOR
	return FStashEditorPreviewBridge::TryIsPurchaseProcessing();
#else
	return false;
#endif
}

void UStashBlueprint::Dismiss()
{
#if PLATFORM_IOS
	StashIOS::Dismiss();
#elif PLATFORM_ANDROID
	AndroidUtils::CallJavaCode<void>(StashHelperClass, "dismiss", "", false);
#elif WITH_EDITOR
	FStashEditorPreviewBridge::TryDismiss();
#endif
}

void UStashBlueprint::ResetPresentationState()
{
#if PLATFORM_IOS
	StashIOS::ResetPresentationState();
#elif PLATFORM_ANDROID
	AndroidUtils::CallJavaCode<void>(StashHelperClass, "resetPresentationState", "", false);
#elif WITH_EDITOR
	FStashEditorPreviewBridge::TryResetPresentationState();
#endif
}

// ---------------------------------------------------------------------------
// System browser
// ---------------------------------------------------------------------------

void UStashBlueprint::OpenBrowser(const FString& URL)
{
	OpenBrowserWithConfig(URL, FStashBrowserConfig());
}

void UStashBlueprint::OpenBrowserWithConfig(const FString& URL, const FStashBrowserConfig& Config)
{
	if (URL.IsEmpty())
	{
		UE_LOG(LogStash, Warning, TEXT("[Stash] OpenBrowser: empty URL"));
		return;
	}
	UE_LOG(LogStash, Log, TEXT("[Stash] OpenBrowser (URL length %d)"), URL.Len());
#if PLATFORM_IOS
	StashIOS::OpenBrowser(URL, Config);
#elif PLATFORM_ANDROID
	AndroidUtils::CallJavaCode<void>(StashHelperClass, "openBrowser", "", true, URL);
#else
#if WITH_EDITOR
	if (TryEditorPreview([&]() { return FStashEditorPreviewBridge::TryOpenBrowser(URL); }))
	{
		return;
	}
#endif
	WarnUnsupported(TEXT("OpenBrowser"));
#endif
}

void UStashBlueprint::CloseBrowser()
{
#if PLATFORM_IOS
	StashIOS::CloseBrowser();
#elif PLATFORM_ANDROID
	AndroidUtils::CallJavaCode<void>(StashHelperClass, "closeBrowser", "", false);
#elif WITH_EDITOR
	FStashEditorPreviewBridge::TryCloseBrowser();
#endif
}

void UStashBlueprint::DismissBrowser()
{
#if PLATFORM_IOS
	StashIOS::DismissBrowser();
#elif WITH_EDITOR
	FStashEditorPreviewBridge::TryDismissBrowser();
#endif
}

// ---------------------------------------------------------------------------
// QR code linking
// ---------------------------------------------------------------------------

void UStashBlueprint::OpenScanner()
{
	OpenScannerWithConfig(FStashScannerConfig());
}

void UStashBlueprint::OpenScannerWithConfig(const FStashScannerConfig& Config)
{
	UE_LOG(LogStash, Log, TEXT("[Stash] OpenScanner"));
#if PLATFORM_IOS
	StashIOS::OpenScanner(Config);
#elif PLATFORM_ANDROID
	AndroidUtils::CallJavaCode<void>(StashHelperClass, "openScanner", "", true,
		Config.HeaderText,
		Config.CalloutTitle,
		Config.CalloutSubtitle,
		Config.CameraUnavailableText,
		Config.ConnectedText,
		Config.InvalidCodeText,
		Config.bShowCallout);
#else
#if WITH_EDITOR
	if (TryEditorPreview([&]() { return FStashEditorPreviewBridge::TryOpenScanner(Config); }))
	{
		return;
	}
#endif
	WarnUnsupported(TEXT("OpenScanner"));
#endif
}

bool UStashBlueprint::IsScannerAvailable()
{
#if PLATFORM_IOS
	return StashIOS::IsScannerAvailable();
#elif PLATFORM_ANDROID
	return AndroidUtils::CallJavaCode<bool>(StashHelperClass, "isScannerAvailable", "", false);
#else
	// The editor preview simulates the scanner.
	return WITH_EDITOR != 0;
#endif
}

// ---------------------------------------------------------------------------
// SDK information and settings
// ---------------------------------------------------------------------------

FString UStashBlueprint::GetSdkVersion()
{
#if PLATFORM_IOS
	return StashIOS::GetSdkVersion();
#elif PLATFORM_ANDROID
	return AndroidUtils::CallJavaStringMethod(StashHelperClass, "getSdkVersion");
#else
	return FString();
#endif
}

void UStashBlueprint::SetInspectableWebViewsEnabled(bool bEnabled)
{
#if PLATFORM_IOS
	StashIOS::SetInspectableWebViewsEnabled(bEnabled);
#elif PLATFORM_ANDROID
	AndroidUtils::CallJavaCode<void>(StashHelperClass, "setInspectableWebViewsEnabled", "", false, bEnabled);
#else
	(void)bEnabled;
#endif
}

bool UStashBlueprint::IsInspectableWebViewsEnabled()
{
#if PLATFORM_IOS
	return StashIOS::IsInspectableWebViewsEnabled();
#elif PLATFORM_ANDROID
	return AndroidUtils::CallJavaCode<bool>(StashHelperClass, "isInspectableWebViewsEnabled", "", false);
#else
	return false;
#endif
}

// ---------------------------------------------------------------------------
// Android: keep-alive service and portrait backdrop
// ---------------------------------------------------------------------------

void UStashBlueprint::SetAndroidKeepAliveEnabled(bool bEnabled)
{
#if PLATFORM_ANDROID
	AndroidUtils::CallJavaCode<void>(StashHelperClass, "setKeepAliveEnabled", "", false, bEnabled);
#elif WITH_EDITOR
	FStashEditorPreviewBridge::TrySetAndroidKeepAliveEnabled(bEnabled);
#else
	(void)bEnabled;
#endif
}

bool UStashBlueprint::IsAndroidKeepAliveEnabled()
{
#if PLATFORM_ANDROID
	return AndroidUtils::CallJavaCode<bool>(StashHelperClass, "isKeepAliveEnabled", "", false);
#else
	return false;
#endif
}

void UStashBlueprint::SetAndroidKeepAliveConfig(const FStashKeepAliveConfig& Config)
{
#if PLATFORM_ANDROID
	AndroidUtils::CallJavaCode<void>(StashHelperClass, "setKeepAliveConfig", "", true,
		Config.NotificationTitle,
		Config.NotificationText,
		Config.NotificationIconDrawableName);
#elif WITH_EDITOR
	FStashEditorPreviewBridge::TrySetAndroidKeepAliveConfig(Config);
#else
	(void)Config;
#endif
}

void UStashBlueprint::SetAndroidCheckoutBackdropBytes(const TArray<uint8>& ImageBytes)
{
#if PLATFORM_ANDROID
	UE_LOG(LogStash, Log, TEXT("[Stash] SetAndroidCheckoutBackdropBytes: %d bytes"), ImageBytes.Num());
	AndroidUtils::CallJavaCode<void>(StashHelperClass, "setBackdropBytes", "", false, ImageBytes);
#elif WITH_EDITOR
	FStashEditorPreviewBridge::TrySetAndroidCheckoutBackdropBytes(ImageBytes);
#else
	(void)ImageBytes;
#endif
}

void UStashBlueprint::ClearAndroidCheckoutBackdrop()
{
#if PLATFORM_ANDROID
	AndroidUtils::CallJavaCode<void>(StashHelperClass, "clearBackdrop", "", false);
#elif WITH_EDITOR
	FStashEditorPreviewBridge::TryClearAndroidCheckoutBackdrop();
#endif
}

// Thin wrappers; the capture (render-thread readback and JPEG encode) is in StashAndroidBackdropCapture.cpp.

void UStashBlueprint::CaptureViewportForAndroidCheckoutBackdrop(UObject* WorldContextObject, FOnStashViewportCaptureComplete OnComplete)
{
	StashScheduleAndroidCheckoutBackdropCapture(WorldContextObject, [OnComplete](TArray<uint8> Bytes) mutable
	{
		OnComplete.ExecuteIfBound(MoveTemp(Bytes));
	});
}

void UStashBlueprint::CaptureViewportForAndroidCheckoutBackdropLatent(UObject* WorldContextObject, TArray<uint8>& OutImageBytes, FLatentActionInfo LatentInfo)
{
	StashCaptureAndroidCheckoutBackdropLatent(WorldContextObject, OutImageBytes, LatentInfo);
}

// ---------------------------------------------------------------------------
// Removed in 3.0.0
// ---------------------------------------------------------------------------

void UStashBlueprint::OpenModal(const FString& URL)
{
	UE_LOG(LogStash, Warning, TEXT("[Stash] Open Modal was removed in 3.0.0 (Stash Native 3 has no modal); opening a checkout card instead."));
	OpenCard(URL);
}

void UStashBlueprint::OpenModalWithConfig(const FString& URL, const FStashModalConfig& Config)
{
	UE_LOG(LogStash, Warning, TEXT("[Stash] Open Modal With Config was removed in 3.0.0 (Stash Native 3 has no modal); opening a checkout card instead."));
	FStashCardConfig CardConfig;
	CardConfig.bAllowDismiss = Config.bAllowDismiss;
	OpenCardWithConfig(URL, CardConfig);
}

FStashModalConfig UStashBlueprint::MakeStashModalConfig(bool bAllowDismiss)
{
	FStashModalConfig Config;
	Config.bAllowDismiss = bAllowDismiss;
	return Config;
}

void UStashBlueprint::SetLandscapeLockWhenCardClosed(bool bEnable)
{
	UE_LOG(LogStash, Warning, TEXT("[Stash] Set Landscape Lock When Card Closed was removed in 3.0.0 and does nothing: the game keeps its orientation. Use Orientation Preference Portrait on the card config."));
	(void)bEnable;
}

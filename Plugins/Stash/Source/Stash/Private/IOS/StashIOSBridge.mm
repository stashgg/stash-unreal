// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - iOS bridge to Stash Native (Stash Native 3.1.0)
//
// Forwards game-thread calls to StashNative on the main thread and delegate callbacks back to
// UStashBlueprint::Handle*, which copies each payload and queues it for the game thread.
// Compiled with ARC (Stash.Build.cs). Orientation is left to the SDK: portrait checkout runs in the
// SDK's own window, so the game's view never rotates.

#include "IOS/StashIOSBridge.h"

#if PLATFORM_IOS

#include "Stash.h"
#include "StashBlueprint.h"

#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#import <StashNative/StashNative.h>
#import "IOS/IOSAppDelegate.h"

#include <atomic>

namespace
{
	/** How long a game-thread state query waits for the main thread before using the cached value. */
	constexpr int64_t StateQueryTimeoutNs = 50 * NSEC_PER_MSEC;

	/** Set by an open until the main thread has handed it to the SDK, so a query in the same frame sees it. */
	std::atomic<bool> GOpenPending{false};
	std::atomic<bool> GCachedPresented{false};
	std::atomic<bool> GCachedProcessing{false};

	FString ToFString(NSString* Value)
	{
		return Value ? FString(UTF8_TO_TCHAR(Value.UTF8String)) : FString();
	}

	/** Nil for an empty string, so the SDK keeps its built-in text. */
	NSString* ToNSStringOrNil(const FString& Value)
	{
		return Value.IsEmpty() ? nil : Value.GetNSString();
	}

	StashNativeOrientationPreference ToNative(EStashOrientationPreference Preference)
	{
		return Preference == EStashOrientationPreference::Portrait
			? StashNativeOrientationPreferencePortrait
			: StashNativeOrientationPreferenceFollowHost;
	}

	EStashScannerError ScannerErrorFromCode(NSInteger Code)
	{
		switch (Code)
		{
		case StashNativeScannerErrorCameraPermissionDenied: return EStashScannerError::CameraPermissionDenied;
		case StashNativeScannerErrorCameraUnavailable: return EStashScannerError::CameraUnavailable;
		case StashNativeScannerErrorCameraConfigurationFailed: return EStashScannerError::CameraConfigurationFailed;
		case StashNativeScannerErrorMissingCameraUsageDescription: return EStashScannerError::MissingCameraUsageDescription;
		case StashNativeScannerErrorScannerUnavailable: return EStashScannerError::ScannerUnavailable;
		default: return EStashScannerError::Unknown;
		}
	}

	void RunOnMain(dispatch_block_t Block)
	{
		if ([NSThread isMainThread])
		{
			Block();
		}
		else
		{
			dispatch_async(dispatch_get_main_queue(), Block);
		}
	}

	/** The view controller to present from: UE's, or whatever it already presents on top. Main thread only. */
	UIViewController* Presenter()
	{
		// IOSViewController is only forward-declared in IOSAppDelegate.h; it is a UIViewController subclass.
		UIViewController* Controller = (UIViewController*)[IOSAppDelegate GetDelegate].IOSController;
		if (Controller == nil)
		{
			Controller = [IOSAppDelegate GetDelegate].Window.rootViewController;
		}
		while (Controller.presentedViewController != nil && !Controller.presentedViewController.isBeingDismissed)
		{
			Controller = Controller.presentedViewController;
		}
		return Controller;
	}

	/** Main thread only. */
	void RefreshCachedState()
	{
		StashNative* Native = [StashNative sharedInstance];
		GCachedPresented = Native.isCurrentlyPresented;
		GCachedProcessing = Native.isPurchaseProcessing;
	}
}

@interface FStashNativeDelegate : NSObject <StashNativeDelegate>
@end

@implementation FStashNativeDelegate

- (void)stashNativeDidCompletePaymentWithOrder:(nullable NSString*)order
{
	RefreshCachedState();
	UStashBlueprint::HandlePaymentSuccess(ToFString(order));
}

- (void)stashNativeDidFailPayment
{
	RefreshCachedState();
	UStashBlueprint::HandlePaymentFailure();
}

- (void)stashNativeDidDismissCard
{
	RefreshCachedState();
	UStashBlueprint::HandleCardDismissed();
}

- (void)stashNativeDidDismissScanner
{
	RefreshCachedState();
	UStashBlueprint::HandleScannerDismissed();
}

- (void)stashNativeDidLoadPage:(double)loadTimeMs
{
	UStashBlueprint::HandlePageLoaded(static_cast<float>(loadTimeMs));
}

- (void)stashNativeDidEncounterNetworkError
{
	RefreshCachedState();
	UStashBlueprint::HandleNetworkError();
}

- (void)stashNativeDidRequestExternalPaymentWithURL:(NSString*)url
{
	RefreshCachedState();
	UStashBlueprint::HandleExternalPayment(ToFString(url));
}

- (void)stashNativeDidDismissBrowser
{
	RefreshCachedState();
	UStashBlueprint::HandleBrowserDismissed();
}

- (void)stashNativeDidScanQRCode:(NSString*)content
{
	RefreshCachedState();
	UStashBlueprint::HandleQrCodeScanned(ToFString(content));
}

- (void)stashNativeScannerDidEncounterError:(NSError*)error
{
	RefreshCachedState();
	UStashBlueprint::HandleScannerError(ScannerErrorFromCode(error.code), ToFString(error.localizedDescription));
}

@end

namespace
{
	/** Strong owner: the SDK holds its delegate weakly. Main thread only. */
	FStashNativeDelegate* GDelegate = nil;

	/** Main thread only. Registers the delegate, or restores it if other code replaced it. */
	void EnsureDelegate()
	{
		if (GDelegate == nil)
		{
			GDelegate = [[FStashNativeDelegate alloc] init];
		}
		if ([StashNative sharedInstance].delegate != GDelegate)
		{
			[StashNative sharedInstance].delegate = GDelegate;
		}
	}

	/** Runs an open on the main thread and keeps the presented state visible to the game meanwhile. */
	void OpenOnMain(dispatch_block_t Open)
	{
		GOpenPending = true;
		RunOnMain(^{
			EnsureDelegate();
			Open();
			RefreshCachedState();
			GOpenPending = false;
		});
	}

	/**
	 * The SDK owns its state on the main thread. Blocking the game thread on the main thread can
	 * deadlock: UE's main thread waits for the game thread while the app suspends. So the query runs
	 * on main with a short timeout, and falls back to the value cached at the last open or event.
	 */
	bool QueryOnMain(bool (*Read)(StashNative*), std::atomic<bool>& Cache)
	{
		if ([NSThread isMainThread])
		{
			Cache = Read([StashNative sharedInstance]);
			return Cache;
		}
		dispatch_semaphore_t Done = dispatch_semaphore_create(0);
		dispatch_async(dispatch_get_main_queue(), ^{
			Cache = Read([StashNative sharedInstance]);
			dispatch_semaphore_signal(Done);
		});
		dispatch_semaphore_wait(Done, dispatch_time(DISPATCH_TIME_NOW, StateQueryTimeoutNs));
		return Cache;
	}
}

namespace StashIOS
{
	void Initialize()
	{
		RunOnMain(^{
			EnsureDelegate();
		});
	}

	void OpenCard(const FString& URL, const FStashCardConfig* Config)
	{
		NSString* PageURL = URL.GetNSString();
		StashNativeCardConfig* NativeConfig = nil;
		if (Config != nullptr)
		{
			NativeConfig = [[StashNativeCardConfig alloc] init];
			NativeConfig.preferredContentWidth = Config->PreferredContentWidth;
			NativeConfig.preferredContentHeight = Config->PreferredContentHeight;
			NativeConfig.maximumContentHeight = Config->MaximumContentHeight;
			NativeConfig.edgeMargin = Config->EdgeMargin;
			NativeConfig.allowDismiss = Config->bAllowDismiss;
			NativeConfig.autoClose = Config->bAutoClose;
			NativeConfig.orientationPreference = ToNative(Config->OrientationPreference);
		}
		OpenOnMain(^{
			[[StashNative sharedInstance] openCardWithURL:PageURL fromViewController:Presenter() config:NativeConfig];
		});
	}

	void OpenBrowser(const FString& URL, const FStashBrowserConfig& Config)
	{
		NSString* PageURL = URL.GetNSString();
		StashNativeBrowserConfig* NativeConfig = [[StashNativeBrowserConfig alloc] init];
		NativeConfig.orientationPreference = ToNative(Config.OrientationPreference);
		RunOnMain(^{
			EnsureDelegate();
			[[StashNative sharedInstance] openBrowserWithURL:PageURL fromViewController:Presenter() config:NativeConfig];
		});
	}

	void OpenScanner(const FStashScannerConfig& Config)
	{
		StashNativeScannerConfig* NativeConfig = [[StashNativeScannerConfig alloc] init];
		NativeConfig.headerText = ToNSStringOrNil(Config.HeaderText);
		NativeConfig.calloutTitle = ToNSStringOrNil(Config.CalloutTitle);
		NativeConfig.calloutSubtitle = ToNSStringOrNil(Config.CalloutSubtitle);
		NativeConfig.cameraUnavailableText = ToNSStringOrNil(Config.CameraUnavailableText);
		NativeConfig.connectedText = ToNSStringOrNil(Config.ConnectedText);
		NativeConfig.invalidCodeText = ToNSStringOrNil(Config.InvalidCodeText);
		NativeConfig.showCallout = Config.bShowCallout;
		OpenOnMain(^{
			[[StashNative sharedInstance] openScannerFromViewController:Presenter() config:NativeConfig];
		});
	}

	void CloseBrowser()
	{
		RunOnMain(^{
			[[StashNative sharedInstance] closeBrowser];
		});
	}

	void DismissBrowser()
	{
		RunOnMain(^{
			[[StashNative sharedInstance] dismissSafariViewController];
		});
	}

	void Dismiss()
	{
		RunOnMain(^{
			[[StashNative sharedInstance] dismiss];
		});
	}

	void ResetPresentationState()
	{
		RunOnMain(^{
			[[StashNative sharedInstance] resetPresentationState];
			RefreshCachedState();
		});
	}

	bool IsCurrentlyPresented()
	{
		const bool bPresented = QueryOnMain([](StashNative* Native) -> bool { return Native.isCurrentlyPresented; }, GCachedPresented);
		return bPresented || GOpenPending;
	}

	bool IsPurchaseProcessing()
	{
		return QueryOnMain([](StashNative* Native) -> bool { return Native.isPurchaseProcessing; }, GCachedProcessing);
	}

	bool IsScannerAvailable()
	{
		// The core resolves the CodeLink scanner by this class name.
		return NSClassFromString(@"StashNativeScannerViewController") != nil;
	}

	FString GetSdkVersion()
	{
		return ToFString([StashNative getVersion]);
	}

	void SetInspectableWebViewsEnabled(bool bEnabled)
	{
		[StashNative setInspectableWebViewsEnabled:bEnabled];
	}

	bool IsInspectableWebViewsEnabled()
	{
		return [StashNative isInspectableWebViewsEnabled];
	}
}

#endif

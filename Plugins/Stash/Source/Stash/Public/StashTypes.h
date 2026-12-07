// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Types, configs and callback signatures (Stash Native 3.1.0)

#pragma once

#include "CoreMinimal.h"

#include "StashTypes.generated.h"

/** Orientation of the checkout card or the Safari sheet on phones. Tablets always follow the game. */
UENUM(BlueprintType)
enum class EStashOrientationPreference : uint8
{
	/** Follow the game's current orientation. */
	FollowHost,
	/** Portrait checkout on phones, also in landscape-only games. The game keeps its orientation. */
	Portrait
};

/** Why the QR scanner could not use the camera. See UStashSubsystem::OnScannerError. */
UENUM(BlueprintType)
enum class EStashScannerError : uint8
{
	/** The player denied camera access. The scanner stays open and offers the system settings. */
	CameraPermissionDenied,
	/** The device has no usable camera. */
	CameraUnavailable,
	/** The camera session could not be set up. The scanner stays open. */
	CameraConfigurationFailed,
	/** iOS: NSCameraUsageDescription is missing from the app's Info.plist. */
	MissingCameraUsageDescription,
	/** Android: the merged manifest does not declare android.permission.CAMERA. */
	CameraPermissionNotDeclared,
	/**
	 * No scanner can be shown: the StashCodeLink plugin is not enabled, or on Android its CameraX or
	 * ZXing libraries are missing from the build. Nothing is presented and no dismissal follows.
	 */
	ScannerUnavailable,
	/** An error code this plugin version does not know. The message has the platform's description. */
	Unknown
};

/**
 * Checkout card sizing and behavior. Dimensions are points (iOS) or dp (Android) of web content,
 * excluding safe areas. The card shrinks to fit shorter content and never exceeds the screen.
 * A default-constructed config carries the native defaults.
 */
USTRUCT(BlueprintType)
struct STASH_API FStashCardConfig
{
	GENERATED_BODY()

	/** Preferred content width. Default 400. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash", meta = (ClampMin = "0", UIMin = "0"))
	float PreferredContentWidth = 400.f;

	/** Preferred (resting) content height, limited by the maximum and the available space. Default 560. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash", meta = (ClampMin = "0", UIMin = "0"))
	float PreferredContentHeight = 560.f;

	/** Height limit when the page expands the card. 0 uses all available height. Default 720. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash", meta = (ClampMin = "0", UIMin = "0"))
	float MaximumContentHeight = 720.f;

	/** Margin between the card and the screen edges. Default 16. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash", meta = (ClampMin = "0", UIMin = "0"))
	float EdgeMargin = 16.f;

	/** Whether the player can dismiss the card (swipe, outside tap, Android Back). Default true. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash")
	bool bAllowDismiss = true;

	/** Close the card after payment success or failure. Default true. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash")
	bool bAutoClose = true;

	/** Portrait checkout on phones, also in landscape games. Default FollowHost. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash")
	EStashOrientationPreference OrientationPreference = EStashOrientationPreference::FollowHost;

	/**
	 * Android only: PNG or JPEG bytes shown behind a portrait card in a landscape game, to hide the
	 * rotation. Fill it with Capture Viewport For Android Checkout Backdrop. Applied immediately before
	 * the card opens; ignored on iOS, which keeps the game visible behind the card.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash")
	TArray<uint8> AndroidCheckoutBackdrop;
};

/** Options for Open Browser With Config. iOS only; Android opens Chrome Custom Tabs as is. */
USTRUCT(BlueprintType)
struct STASH_API FStashBrowserConfig
{
	GENERATED_BODY()

	/** Portrait Safari on iPhone, also in landscape games. Default FollowHost. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash")
	EStashOrientationPreference OrientationPreference = EStashOrientationPreference::FollowHost;
};

/** Text shown by the QR scanner. Empty strings keep the built-in wording. */
USTRUCT(BlueprintType)
struct STASH_API FStashScannerConfig
{
	GENERATED_BODY()

	/** Default: "Scan QR code". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash")
	FString HeaderText;

	/** Default: "Scan the webshop code". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash")
	FString CalloutTitle;

	/** Default: "Keep the QR code centered inside the frame." */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash")
	FString CalloutSubtitle;

	/** Default: "Camera unavailable". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash")
	FString CameraUnavailableText;

	/** Default: "Connected". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash")
	FString ConnectedText;

	/** Shown while a scanned QR code is not a webshop linking code. Default: "Not valid linking code". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash")
	FString InvalidCodeText;

	/** False removes the info callout and gives its space to the scan frame. Default true. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash")
	bool bShowCallout = true;
};

/** Android only: notification for the keep-alive foreground service used while the browser is open. */
USTRUCT(BlueprintType)
struct STASH_API FStashKeepAliveConfig
{
	GENERATED_BODY()

	/** Notification title shown while the player is outside the game. Empty uses the SDK default. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash")
	FString NotificationTitle;

	/** Notification text. Empty uses the SDK default. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash")
	FString NotificationText;

	/**
	 * Base name of a drawable in the game's APK (no @drawable/, no extension), for example
	 * "stash_icon" for res/drawable/stash_icon.png. Empty uses the SDK default icon.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash",
		meta = (DisplayName = "Notification Icon Drawable Name (Android)"))
	FString NotificationIconDrawableName;
};

/**
 * Removed in 3.0.0: Stash Native 3 has no centered modal. Open Modal and Open Modal With Config
 * open a checkout card instead; only bAllowDismiss carries over.
 */
USTRUCT(BlueprintType, meta = (DisplayName = "Stash Modal Config (Deprecated)"))
struct STASH_API FStashModalConfig
{
	GENERATED_BODY()

	/** Carried over to the card's bAllowDismiss. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stash")
	bool bAllowDismiss = true;
};

// Callback signatures. Bind through UStashSubsystem (Get Stash Subsystem in Blueprint). Parameters are
// by value so events that existed in 2.x keep their Blueprint signatures.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnStashPaymentSuccess, FString, Order);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnStashPaymentFailure);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnStashCardDismissed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnStashPageLoaded, float, LoadTimeMs);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnStashNetworkError);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnStashExternalPayment, FString, URL);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnStashBrowserDismissed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnStashQrCodeScanned, FString, Content);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnStashScannerDismissed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnStashScannerError, EStashScannerError, Error, FString, Message);

/** Fired after an end-of-frame viewport read with JPEG bytes for the Android checkout backdrop, or empty on failure. */
DECLARE_DYNAMIC_DELEGATE_OneParam(FOnStashViewportCaptureComplete, TArray<uint8>, ImageBytes);

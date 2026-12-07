// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Game Instance Subsystem with the Stash events (Stash Native 3.1.0)

#pragma once

#include <Subsystems/GameInstanceSubsystem.h>

#include "StashTypes.h"

#include "StashSubsystem.generated.h"

/**
 * Carries the Stash events as Blueprint-assignable delegates. Get it with Get Stash Subsystem.
 * Events arrive on the game thread, in the order Stash Native sent them.
 */
UCLASS()
class STASH_API UStashSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * Payment succeeded. Order is the string the checkout page passed (plain text or JSON), or empty.
	 * With auto close on, the card has already closed, so a new card can open from this event.
	 */
	UPROPERTY(BlueprintAssignable, Category = "Stash")
	FOnStashPaymentSuccess OnPaymentSuccess;

	/** Payment failed. With auto close on, the card has already closed. */
	UPROPERTY(BlueprintAssignable, Category = "Stash")
	FOnStashPaymentFailure OnPaymentFailure;

	/**
	 * The checkout card was dismissed by the player, the page (window.close()), Dismiss, or the system.
	 * Not fired after a payment closed the card, a network error, or a browser handoff: those end with their own events.
	 */
	UPROPERTY(BlueprintAssignable, Category = "Stash")
	FOnStashCardDismissed OnCardDismissed;

	/** The checkout page finished loading. Argument: load time in milliseconds. */
	UPROPERTY(BlueprintAssignable, Category = "Stash")
	FOnStashPageLoaded OnPageLoaded;

	/** Checkout ended because of a network error. The card is already dismissed; On Card Dismissed does not fire. */
	UPROPERTY(BlueprintAssignable, Category = "Stash")
	FOnStashNetworkError OnNetworkError;

	/**
	 * Checkout sent the payment to the browser (for example Klarna or Cash App). Informational: do not open another card here.
	 * By default the card closes without On Card Dismissed and the flow ends with On Browser Dismissed. When the page asks to
	 * keep the card open, the browser opens over it, no browser event follows, and the card ends with its own events.
	 */
	UPROPERTY(BlueprintAssignable, Category = "Stash")
	FOnStashExternalPayment OnExternalPayment;

	/**
	 * The browser closed (or could not open) after Open Browser or an external payment that closed the card.
	 * Not fired for a browser over a card that stays open, after Dismiss Browser, or after Reset Presentation State.
	 */
	UPROPERTY(BlueprintAssignable, Category = "Stash")
	FOnStashBrowserDismissed OnBrowserDismissed;

	/**
	 * The scanner read a webshop linking QR code. Content is the linking code only, read from the shop's
	 * linking page URL or from the game's deep link. Fired once, after the scanner has closed. Other QR
	 * codes keep the scanner open, show Invalid Code Text and do not fire this.
	 */
	UPROPERTY(BlueprintAssignable, Category = "Stash")
	FOnStashQrCodeScanned OnQrCodeScanned;

	/** The scanner closed without a result. */
	UPROPERTY(BlueprintAssignable, Category = "Stash")
	FOnStashScannerDismissed OnScannerDismissed;

	/**
	 * The scanner cannot use the camera. Message is the iOS error description, or on Android the error name
	 * (for example CAMERA_PERMISSION_DENIED). Except for ScannerUnavailable, the scanner stays open so the player
	 * can close it or grant access in Settings.
	 */
	UPROPERTY(BlueprintAssignable, Category = "Stash")
	FOnStashScannerError OnScannerError;
};

// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Sample app: device safe area (Stash Native 3.1.0)

#pragma once

#include "CoreMinimal.h"

/**
 * The screen's safe area insets in pixels, so the sample's UI clears the notch and the home indicator.
 * On iOS they come from UIKit (the key window's safeAreaInsets); elsewhere they are zero and SSafeZone,
 * or the system's own letterboxing on Android, takes care of it.
 */
namespace StashSampleSafeArea
{
	/** Re-reads the insets (on iOS on the main thread; the result arrives a moment later). */
	void Refresh();

	/** Last known insets in pixels: left, top, right, bottom. */
	FMargin PixelInsets();

	/** True where PixelInsets is the source of truth (iOS). */
	bool IsNative();

	/** True on an iPhone, including in the Simulator; false on iPad and on other platforms. */
	bool IsPhone();
}

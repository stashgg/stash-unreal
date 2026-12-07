// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Sample app: device safe area, platforms without native insets (Stash Native 3.0.0)

#include "StashSampleSafeArea.h"

#if !PLATFORM_IOS
void StashSampleSafeArea::Refresh() {}
FMargin StashSampleSafeArea::PixelInsets() { return FMargin(0); }
bool StashSampleSafeArea::IsNative() { return false; }
bool StashSampleSafeArea::IsPhone() { return false; }
#endif

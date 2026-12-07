// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Sample app: device safe area on iOS (Stash Native 3.0.0)

#include "../StashSampleSafeArea.h"

#import <UIKit/UIKit.h>

#include <atomic>

namespace
{
	std::atomic<float> Left{0}, Top{0}, Right{0}, Bottom{0};
}

void StashSampleSafeArea::Refresh()
{
	// UIKit is main-thread only; the game thread reads the cached values.
	dispatch_async(dispatch_get_main_queue(), ^{
		UIWindow* Window = nil;
		for (UIScene* Scene in UIApplication.sharedApplication.connectedScenes)
		{
			if (![Scene isKindOfClass:UIWindowScene.class])
			{
				continue;
			}
			for (UIWindow* Candidate in ((UIWindowScene*)Scene).windows)
			{
				if (Candidate.isKeyWindow || !Window)
				{
					Window = Candidate;
				}
			}
		}
		if (!Window)
		{
			return;
		}
		const UIEdgeInsets Insets = Window.safeAreaInsets;
		const CGFloat Scale = Window.screen.nativeScale;
		Left = float(Insets.left * Scale);
		Top = float(Insets.top * Scale);
		Right = float(Insets.right * Scale);
		Bottom = float(Insets.bottom * Scale);
	});
}

FMargin StashSampleSafeArea::PixelInsets()
{
	return FMargin(Left.load(), Top.load(), Right.load(), Bottom.load());
}

bool StashSampleSafeArea::IsNative()
{
	return true;
}

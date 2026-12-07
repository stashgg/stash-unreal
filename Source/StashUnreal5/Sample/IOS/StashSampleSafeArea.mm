// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Sample app: device safe area on iOS (Stash Native 3.1.0)

#include "../StashSampleSafeArea.h"

#import <UIKit/UIKit.h>

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <sys/sysctl.h>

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

bool StashSampleSafeArea::IsPhone()
{
	// The hardware model ("iPhone18,1", "iPad16,3") rather than UIKit's idiom: it can be read on the game thread.
	// The Simulator reports the Mac's model and names the simulated device in its environment.
	static const bool bPhone = []
	{
		if (const char* Simulated = std::getenv("SIMULATOR_MODEL_IDENTIFIER"))
		{
			return std::strncmp(Simulated, "iPhone", 6) == 0;
		}
		char Model[64] = {};
		size_t Length = sizeof(Model) - 1;
		return sysctlbyname("hw.machine", Model, &Length, nullptr, 0) == 0 && std::strncmp(Model, "iPhone", 6) == 0;
	}();
	return bPhone;
}

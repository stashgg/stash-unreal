// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Module Implementation (Stash Native 3.1.0)

#include "Stash.h"

#if PLATFORM_ANDROID
#include "Android/Utils/AndroidUtils.h"
#endif

#if PLATFORM_IOS
#include "IOS/StashIOSBridge.h"
#endif

// Define the log category declared in Stash.h
DEFINE_LOG_CATEGORY(LogStash);

void FStashModule::StartupModule()
{
	Initialize();
}

void FStashModule::ShutdownModule()
{
	// Nothing to release: the SDK singletons live as long as the app, and the delegate or listener
	// registration stays valid because the module is never unloaded on device.
}

void FStashModule::Initialize()
{
	// Register the SDK listener or delegate on the main thread before the first open.
#if PLATFORM_ANDROID
	AndroidUtils::Initialize();
	AndroidUtils::CallJavaCode<void>("com/Plugins/Stash/StashHelper", "initialize", "", false);
#endif

#if PLATFORM_IOS
	StashIOS::Initialize();
#endif
}

bool FStashModule::IsSupported()
{
#if PLATFORM_ANDROID
	return AndroidUtils::IsPlatformSupported();
#elif PLATFORM_IOS
	return true;
#else
	return false;
#endif
}

IMPLEMENT_MODULE(FStashModule, Stash)

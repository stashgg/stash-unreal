// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Editor preview bridge forwarder (Stash Native 3.1.0)

#include "StashEditorPreviewBridge.h"
#include "Stash.h"

#if WITH_EDITOR
namespace
{
	TWeakPtr<IStashEditorPreviewBridge> GStashEditorPreviewBridge;
}
#endif

void FStashEditorPreviewBridge::Register(TSharedPtr<IStashEditorPreviewBridge> InBridge)
{
#if WITH_EDITOR
	GStashEditorPreviewBridge = InBridge;
#endif
}

void FStashEditorPreviewBridge::Unregister()
{
#if WITH_EDITOR
	GStashEditorPreviewBridge.Reset();
#endif
}

// All Try* calls run on the game thread: the bridge drives Slate and WebBrowser widgets.
// IsAvailable() gates only the Open* calls; queries, setters and closes always reach the bridge.
TSharedPtr<IStashEditorPreviewBridge> FStashEditorPreviewBridge::GetBridge()
{
#if WITH_EDITOR
	return GStashEditorPreviewBridge.Pin();
#else
	return nullptr;
#endif
}

namespace
{
	template <typename FCall>
	bool CallOpen(TSharedPtr<IStashEditorPreviewBridge> Bridge, FCall&& Call)
	{
		return Bridge && Bridge->IsAvailable() && Call(*Bridge);
	}
}

bool FStashEditorPreviewBridge::TryOpenCard(const FString& URL, const FStashCardConfig& Config)
{
	return CallOpen(GetBridge(), [&](IStashEditorPreviewBridge& B) { return B.OpenCard(URL, Config); });
}

bool FStashEditorPreviewBridge::TryOpenBrowser(const FString& URL)
{
	return CallOpen(GetBridge(), [&](IStashEditorPreviewBridge& B) { return B.OpenBrowser(URL); });
}

bool FStashEditorPreviewBridge::TryOpenScanner(const FStashScannerConfig& Config)
{
	return CallOpen(GetBridge(), [&](IStashEditorPreviewBridge& B) { return B.OpenScanner(Config); });
}

bool FStashEditorPreviewBridge::TryCloseBrowser()
{
	TSharedPtr<IStashEditorPreviewBridge> Bridge = GetBridge();
	return Bridge && Bridge->CloseBrowser();
}

bool FStashEditorPreviewBridge::TryDismissBrowser()
{
	TSharedPtr<IStashEditorPreviewBridge> Bridge = GetBridge();
	return Bridge && Bridge->DismissBrowser();
}

bool FStashEditorPreviewBridge::TryDismiss()
{
	TSharedPtr<IStashEditorPreviewBridge> Bridge = GetBridge();
	return Bridge && Bridge->Dismiss();
}

bool FStashEditorPreviewBridge::TryResetPresentationState()
{
	TSharedPtr<IStashEditorPreviewBridge> Bridge = GetBridge();
	return Bridge && Bridge->ResetPresentationState();
}

bool FStashEditorPreviewBridge::TryIsCurrentlyPresented()
{
	TSharedPtr<IStashEditorPreviewBridge> Bridge = GetBridge();
	return Bridge && Bridge->IsCurrentlyPresented();
}

bool FStashEditorPreviewBridge::TryIsPurchaseProcessing()
{
	TSharedPtr<IStashEditorPreviewBridge> Bridge = GetBridge();
	return Bridge && Bridge->IsPurchaseProcessing();
}

void FStashEditorPreviewBridge::TrySetAndroidKeepAliveEnabled(bool bEnabled)
{
	if (TSharedPtr<IStashEditorPreviewBridge> Bridge = GetBridge())
	{
		Bridge->SetAndroidKeepAliveEnabled(bEnabled);
	}
}

void FStashEditorPreviewBridge::TrySetAndroidKeepAliveConfig(const FStashKeepAliveConfig& Config)
{
	if (TSharedPtr<IStashEditorPreviewBridge> Bridge = GetBridge())
	{
		Bridge->SetAndroidKeepAliveConfig(Config);
	}
}

void FStashEditorPreviewBridge::TrySetAndroidCheckoutBackdropBytes(const TArray<uint8>& ImageBytes)
{
	if (TSharedPtr<IStashEditorPreviewBridge> Bridge = GetBridge())
	{
		Bridge->SetAndroidCheckoutBackdropBytes(ImageBytes);
	}
}

void FStashEditorPreviewBridge::TryClearAndroidCheckoutBackdrop()
{
	if (TSharedPtr<IStashEditorPreviewBridge> Bridge = GetBridge())
	{
		Bridge->ClearAndroidCheckoutBackdrop();
	}
}

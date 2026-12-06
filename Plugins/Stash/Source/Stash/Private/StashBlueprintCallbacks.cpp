// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Native to game callback path (Stash Native 3.0.0)
//
// The platform bridges (StashHelper.java through JNI, StashIOSBridge.mm) call the Handle* functions
// below on the platform UI thread. Each event is copied, queued for the game thread, and broadcast on
// UStashSubsystem there, in the order it arrived.

#include "StashBlueprint.h"
#include "Stash.h"
#include "StashSubsystem.h"
#include "Async/Async.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"

namespace
{
#if WITH_EDITOR
	TWeakObjectPtr<UWorld> GEditorPreviewCallbackWorld;
#endif

	/** Resolves subsystem for Blueprint (explicit context) or native callbacks (nullptr → current play world). */
	UStashSubsystem* GetStashSubsystemFromContext(UObject* WorldContextObject)
	{
		// GetWorldFromContextObject handles worlds, actors, widgets, components, and game instances uniformly.
		UWorld* World = (WorldContextObject && GEngine)
			? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull)
			: nullptr;
		if (!World && GEngine)
		{
#if WITH_EDITOR
			if (GEditorPreviewCallbackWorld.IsValid())
			{
				World = GEditorPreviewCallbackWorld.Get();
			}
			if (!World && GIsEditor)
			{
				for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
				{
					if (Ctx.World() && Ctx.WorldType == EWorldType::PIE)
					{
						World = Ctx.World();
						break;
					}
				}
			}
#endif
			if (!World)
			{
				World = GEngine->GetCurrentPlayWorld();
			}
		}
		UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		return GI ? GI->GetSubsystem<UStashSubsystem>() : nullptr;
	}

	/**
	 * Native callbacks arrive off the game thread (Android main thread, iOS main thread). Resolve the
	 * subsystem and the editor preview world only inside the game-thread task: doing it on the calling
	 * thread would race world creation and teardown and garbage collection. Capture payloads only.
	 * Game-thread tasks run in submission order, so events keep their native order.
	 */
	template <typename FBroadcast>
	void BroadcastStashEvent(const TCHAR* EventName, FBroadcast&& Broadcast)
	{
		AsyncTask(ENamedThreads::GameThread, [EventName, Broadcast = Forward<FBroadcast>(Broadcast)]() mutable
		{
			if (UStashSubsystem* Sub = GetStashSubsystemFromContext(nullptr))
			{
				Broadcast(*Sub);
			}
			else
			{
				UE_LOG(LogStash, Warning, TEXT("[Stash] %s dropped: no game instance with a Stash Subsystem. In the editor, open Stash UI during Play In Editor."), EventName);
			}
		});
	}
}

#if WITH_EDITOR
void UStashBlueprint::SetEditorPreviewCallbackWorld(UWorld* World)
{
	GEditorPreviewCallbackWorld = World;
}

void UStashBlueprint::ClearEditorPreviewCallbackWorld()
{
	GEditorPreviewCallbackWorld.Reset();
}
#endif

// ---------------------------------------------------------------------------
// Blueprint API — subsystem accessor
// ---------------------------------------------------------------------------

UStashSubsystem* UStashBlueprint::GetStashSubsystem(UObject* WorldContextObject)
{
	return GetStashSubsystemFromContext(WorldContextObject);
}

// ---------------------------------------------------------------------------
// Native callback entry points (StashHelper.java, StashIOSBridge.mm, editor preview)
// ---------------------------------------------------------------------------

void UStashBlueprint::HandlePaymentSuccess(const FString& Order)
{
	// The order payload can carry purchase details; log its length only.
	UE_LOG(LogStash, Log, TEXT("[Stash] Payment success (order length %d)"), Order.Len());
	BroadcastStashEvent(TEXT("OnPaymentSuccess"), [Order](UStashSubsystem& Sub) { Sub.OnPaymentSuccess.Broadcast(Order); });
}

void UStashBlueprint::HandlePaymentFailure()
{
	UE_LOG(LogStash, Log, TEXT("[Stash] Payment failure"));
	BroadcastStashEvent(TEXT("OnPaymentFailure"), [](UStashSubsystem& Sub) { Sub.OnPaymentFailure.Broadcast(); });
}

void UStashBlueprint::HandleCardDismissed()
{
	UE_LOG(LogStash, Log, TEXT("[Stash] Card dismissed"));
	BroadcastStashEvent(TEXT("OnCardDismissed"), [](UStashSubsystem& Sub) { Sub.OnCardDismissed.Broadcast(); });
}

void UStashBlueprint::HandlePageLoaded(float LoadTimeMs)
{
	UE_LOG(LogStash, Log, TEXT("[Stash] Page loaded in %.0f ms"), LoadTimeMs);
	BroadcastStashEvent(TEXT("OnPageLoaded"), [LoadTimeMs](UStashSubsystem& Sub) { Sub.OnPageLoaded.Broadcast(LoadTimeMs); });
}

void UStashBlueprint::HandleNetworkError()
{
	UE_LOG(LogStash, Warning, TEXT("[Stash] Network error"));
	BroadcastStashEvent(TEXT("OnNetworkError"), [](UStashSubsystem& Sub) { Sub.OnNetworkError.Broadcast(); });
}

void UStashBlueprint::HandleExternalPayment(const FString& URL)
{
	// Payment URLs carry session tokens; log the length only.
	UE_LOG(LogStash, Log, TEXT("[Stash] External payment (URL length %d)"), URL.Len());
	BroadcastStashEvent(TEXT("OnExternalPayment"), [URL](UStashSubsystem& Sub) { Sub.OnExternalPayment.Broadcast(URL); });
}

void UStashBlueprint::HandleBrowserDismissed()
{
	UE_LOG(LogStash, Log, TEXT("[Stash] Browser dismissed"));
	BroadcastStashEvent(TEXT("OnBrowserDismissed"), [](UStashSubsystem& Sub) { Sub.OnBrowserDismissed.Broadcast(); });
}

void UStashBlueprint::HandleQrCodeScanned(const FString& Content)
{
	UE_LOG(LogStash, Log, TEXT("[Stash] QR code scanned (length %d)"), Content.Len());
	BroadcastStashEvent(TEXT("OnQrCodeScanned"), [Content](UStashSubsystem& Sub) { Sub.OnQrCodeScanned.Broadcast(Content); });
}

void UStashBlueprint::HandleScannerDismissed()
{
	UE_LOG(LogStash, Log, TEXT("[Stash] Scanner dismissed"));
	BroadcastStashEvent(TEXT("OnScannerDismissed"), [](UStashSubsystem& Sub) { Sub.OnScannerDismissed.Broadcast(); });
}

void UStashBlueprint::HandleScannerError(EStashScannerError Error, const FString& Message)
{
	UE_LOG(LogStash, Warning, TEXT("[Stash] Scanner error %s: %s"), *UEnum::GetValueAsString(Error), *Message);
	BroadcastStashEvent(TEXT("OnScannerError"), [Error, Message](UStashSubsystem& Sub) { Sub.OnScannerError.Broadcast(Error, Message); });
}

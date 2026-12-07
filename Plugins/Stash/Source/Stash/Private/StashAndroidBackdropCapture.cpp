// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Android portrait checkout backdrop capture (Stash Native 3.1.0)
//
// Captures the game viewport through the engine's screenshot path (FScreenshotRequest and
// UGameViewportClient::OnScreenshotCaptured), encodes it to JPEG off the game thread, and returns the
// bytes on the game thread. The screenshot path reads the viewport correctly on every RHI and engine
// version, which the previous direct backbuffer readback did not (FSceneViewport::GetViewportRHI is gone
// in UE 5.8).

#include "StashAndroidBackdropCapture.h"
#include "Stash.h"
#include "Async/Async.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "LatentActions.h"
#include "TimerManager.h"

#if PLATFORM_ANDROID
#include "Engine/GameViewportClient.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Modules/ModuleManager.h"
#include "UnrealClient.h"
#endif

namespace
{
#if PLATFORM_ANDROID
	/** Frames to wait for the screenshot; the viewport may not draw for a few frames around a rotation. */
	constexpr int32 StashBackdropMaxWaitFrames = 30;
	constexpr int32 StashBackdropJpegQuality = 85;

	struct FStashCaptureState
	{
		TWeakObjectPtr<UWorld> WeakWorld;
		TFunction<void(TArray<uint8>)> OnDone;
		FDelegateHandle ScreenshotHandle;
		int32 FramesWaited = 0;
		bool bCaptured = false;
		bool bDone = false;
	};

	TArray<uint8> EncodeViewportBitmapToJpeg(const TArray<FColor>& Bitmap, const FIntPoint& Size)
	{
		TArray<uint8> OutBytes;
		if (Bitmap.Num() == 0 || Size.X <= 0 || Size.Y <= 0 || Bitmap.Num() != Size.X * Size.Y)
		{
			return OutBytes;
		}
		IImageWrapperModule& ImageWrapperModule = FModuleManager::GetModuleChecked<IImageWrapperModule>(FName("ImageWrapper"));
		TSharedPtr<IImageWrapper> ImageWrapper = ImageWrapperModule.CreateImageWrapper(EImageFormat::JPEG);
		if (!ImageWrapper.IsValid() || !ImageWrapper->SetRaw(Bitmap.GetData(), Bitmap.Num() * sizeof(FColor), Size.X, Size.Y, ERGBFormat::BGRA, 8))
		{
			UE_LOG(LogStash, Warning, TEXT("[StashBackdrop] JPEG encode failed (%dx%d)"), Size.X, Size.Y);
			return OutBytes;
		}
		const TArray64<uint8>& Compressed = ImageWrapper->GetCompressed(StashBackdropJpegQuality);
		OutBytes.Append(Compressed.GetData(), static_cast<int32>(Compressed.Num()));
		return OutBytes;
	}

	/** Game thread. Delivers the result once and releases the screenshot binding. */
	void FinishCapture(const TSharedRef<FStashCaptureState>& State, TArray<uint8> Bytes)
	{
		if (State->bDone)
		{
			return;
		}
		State->bDone = true;
		UGameViewportClient::OnScreenshotCaptured().Remove(State->ScreenshotHandle);
		if (!State->bCaptured)
		{
			// Drop the pending request, or the engine would later save it as a screenshot file.
			FScreenshotRequest::Reset();
		}
		State->OnDone(MoveTemp(Bytes));
	}

	/** Game thread. Gives up when no screenshot arrives within StashBackdropMaxWaitFrames. */
	void WaitForScreenshot(TSharedRef<FStashCaptureState> State)
	{
		if (State->bDone || State->bCaptured)
		{
			return;
		}
		UWorld* World = State->WeakWorld.Get();
		if (!World)
		{
			FinishCapture(State, TArray<uint8>());
			return;
		}
		if (++State->FramesWaited > StashBackdropMaxWaitFrames)
		{
			UE_LOG(LogStash, Warning, TEXT("[StashBackdrop] No viewport screenshot after %d frames; continuing without a backdrop"), StashBackdropMaxWaitFrames);
			FinishCapture(State, TArray<uint8>());
			return;
		}
		World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([State]()
		{
			WaitForScreenshot(State);
		}));
	}

	/** Game thread. */
	void StartCapture(TSharedRef<FStashCaptureState> State)
	{
		if (!GEngine || !GEngine->GameViewport)
		{
			UE_LOG(LogStash, Warning, TEXT("[StashBackdrop] No game viewport; continuing without a backdrop"));
			FinishCapture(State, TArray<uint8>());
			return;
		}

		// Module loading is game-thread only; the background encode only looks the module up.
		FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName("ImageWrapper"));

		// While a delegate is bound, the engine hands screenshots to it instead of writing files. The
		// binding lives for this one capture only. The delegate is engine-wide: a screenshot the game takes
		// in the same frames would reach this binding too, so avoid capturing while the game takes its own.
		State->ScreenshotHandle = UGameViewportClient::OnScreenshotCaptured().AddLambda(
			[State](int32 Width, int32 Height, const TArray<FColor>& Colors)
			{
				if (State->bDone || State->bCaptured)
				{
					return;
				}
				State->bCaptured = true;
				TArray<FColor> Bitmap = Colors;
				const FIntPoint Size(Width, Height);
				// Encoding a full-screen JPEG takes tens of milliseconds; keep it off the game thread.
				AsyncTask(ENamedThreads::AnyBackgroundThreadNormalTask, [State, Bitmap = MoveTemp(Bitmap), Size]()
				{
					TArray<uint8> Jpeg = EncodeViewportBitmapToJpeg(Bitmap, Size);
					UE_LOG(LogStash, Log, TEXT("[StashBackdrop] Captured %dx%d, JPEG %d bytes"), Size.X, Size.Y, Jpeg.Num());
					AsyncTask(ENamedThreads::GameThread, [State, Jpeg = MoveTemp(Jpeg)]() mutable
					{
						FinishCapture(State, MoveTemp(Jpeg));
					});
				});
			});

		// Without Slate UI: the game view, as the card's backdrop. Restricted to the game viewport.
		FScreenshotRequest::RequestScreenshot(/*bInShowUI*/ false, /*bInRestrictToGameViewport*/ true);
		WaitForScreenshot(State);
	}
#endif

	class FStashLatentCaptureState
	{
	public:
		TArray<uint8> CapturedBytes;
		bool bFinished = false;
	};

	class FStashViewportCaptureLatentAction : public FPendingLatentAction
	{
	public:
		FName ExecutionFunction;
		int32 OutputLink;
		FWeakObjectPtr CallbackTarget;
		TArray<uint8>& OutImageBytes;
		TSharedRef<FStashLatentCaptureState> CaptureState;

		FStashViewportCaptureLatentAction(
			const FLatentActionInfo& LatentInfo,
			TArray<uint8>& InOutImageBytes,
			TSharedRef<FStashLatentCaptureState> InCaptureState)
			: ExecutionFunction(LatentInfo.ExecutionFunction)
			, OutputLink(LatentInfo.Linkage)
			, CallbackTarget(LatentInfo.CallbackTarget)
			, OutImageBytes(InOutImageBytes)
			, CaptureState(InCaptureState)
		{
		}

		virtual void UpdateOperation(FLatentResponse& Response) override
		{
			if (CaptureState->bFinished)
			{
				OutImageBytes = MoveTemp(CaptureState->CapturedBytes);
			}
			Response.FinishAndTriggerIf(CaptureState->bFinished, ExecutionFunction, OutputLink, CallbackTarget);
		}
	};

	static void BeginLatentBackdropCapture(
		UWorld* World,
		UObject* WorldContextObject,
		TArray<uint8>& OutImageBytes,
		const FLatentActionInfo& LatentInfo)
	{
		FLatentActionManager& LatentManager = World->GetLatentActionManager();
		// Ignore re-entry while a capture is already in flight for this UUID (same guard as
		// UKismetSystemLibrary::Delay). Without it the Completed pin fires twice and two writers
		// race on the same OutImageBytes persistent-frame reference.
		if (LatentManager.FindExistingAction<FStashViewportCaptureLatentAction>(LatentInfo.CallbackTarget, LatentInfo.UUID) != nullptr)
		{
			return;
		}

		TSharedRef<FStashLatentCaptureState> CaptureState = MakeShared<FStashLatentCaptureState>();
		// FPendingLatentAction is heap-allocated; FLatentActionManager owns and deletes it.
		FStashViewportCaptureLatentAction* LatentAction = new FStashViewportCaptureLatentAction(LatentInfo, OutImageBytes, CaptureState);
		LatentManager.AddNewAction(LatentInfo.CallbackTarget, LatentInfo.UUID, LatentAction);

		TWeakObjectPtr<UWorld> WeakWorld(World);
		StashScheduleAndroidCheckoutBackdropCapture(WorldContextObject, [CaptureState, WeakWorld](TArray<uint8> Bytes) mutable
			{
				if (!WeakWorld.IsValid())
				{
					return;
				}
				CaptureState->CapturedBytes = MoveTemp(Bytes);
				CaptureState->bFinished = true;
			});
	}
}

// ---------------------------------------------------------------------------
// Public entry points (called from UStashBlueprint capture nodes)
// ---------------------------------------------------------------------------

void StashScheduleAndroidCheckoutBackdropCapture(UObject* WorldContextObject, TFunction<void(TArray<uint8>)> OnDone)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World)
	{
		UE_LOG(LogStash, Warning, TEXT("[StashBackdrop] CaptureViewport: no world from context, returning no bytes"));
		OnDone(TArray<uint8>());
		return;
	}

#if PLATFORM_ANDROID
	TSharedRef<FStashCaptureState> State = MakeShared<FStashCaptureState>();
	State->WeakWorld = World;
	State->OnDone = MoveTemp(OnDone);
	StartCapture(State);
#else
	UE_LOG(LogStash, Verbose, TEXT("[StashBackdrop] CaptureViewport: non-Android, empty bytes"));
	OnDone(TArray<uint8>());
#endif
}

void StashCaptureAndroidCheckoutBackdropLatent(UObject* WorldContextObject, TArray<uint8>& OutImageBytes, FLatentActionInfo LatentInfo)
{
	if (UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr)
	{
		BeginLatentBackdropCapture(World, WorldContextObject, OutImageBytes, LatentInfo);
		return;
	}

	UE_LOG(LogStash, Warning, TEXT("[StashBackdrop] CaptureViewportLatent: no world from context, returning no bytes"));
	OutImageBytes.Reset();
}

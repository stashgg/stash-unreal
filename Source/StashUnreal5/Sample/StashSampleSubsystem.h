// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Sample app: state, actions and Stash events (Stash Native 3.0.0)

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "StashTypes.h"
#include "StashSampleSave.h"

#include "StashSampleSubsystem.generated.h"

class SStashSampleApp;
class UTexture2D;
struct FStashSampleStyle;

/** One product of the sample shop (the demo game store). */
struct FStashShopProduct
{
	FString Id;
	FString Name;
	FString Description;
	FString Price;          // "4.99"
	FName Icon;             // texture name under /Game/StashSample/Art
	FName Card;             // card_purple, ...
	FName Slot;             // itemSlot_purple, ...
	FString Platform;       // purchase platform sent with the link: IOS or ANDROID
};

/** What a successful purchase delivered, for the result dialog. */
struct FStashShopGrant
{
	FString Label;
	FName Icon;
};

/**
 * The Stash sample app. Shows the test UI (Test, Settings, Sample Shop, Instances) when the game starts, keeps the
 * presentation options, signs links with the selected instance, and turns every Stash event into a callback chip.
 * The calls into the Stash plugin are in the Actions and Events sections of the .cpp; the rest is sample plumbing.
 */
UCLASS()
class UStashSampleSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Shows the sample UI on the game viewport. Called once the viewport exists; safe to call again. */
	UFUNCTION(BlueprintCallable, Category = "Stash Sample")
	void ShowSampleUI();

	// ---- options the Settings screens edit (not saved, like the Unity sample) ----
	FStashCardConfig CardConfig;
	bool bCaptureBackdrop = false;  // Android: snapshot the game behind a portrait card
	FStashBrowserConfig BrowserConfig;
	bool bKeepAlive = false;        // Android: foreground service while the browser is open
	FStashScannerConfig ScannerConfig;
	bool IsLandscapeLocked() const { return bLockLandscape; }
	/** Settings > Lock app to landscape: off rotates with the device, on stays in landscape (the landscape-only game case). */
	void SetLockLandscape(bool bLock);

	// ---- actions ----
	void OpenCard(const FString& Url);
	void OpenBrowser(const FString& Url);
	void OpenScanner();
	/** Signs a quick pay link with the selected instance and passes it to Open. */
	void GenerateCheckout(TFunction<void(const FString&)> Open);
	/** Signs a webshop link with the selected instance and passes it to Open. */
	void GenerateWebshop(TFunction<void(const FString&)> Open);
	FString SdkVersion() const;

	// ---- instances ----
	UStashSampleSave* State() const { return Save; }
	FStashSampleInstance* SelectedInstance();
	FStashSampleInstance& AddInstance();
	void DeleteInstance(const FString& Id);
	void SelectInstance(const FString& Id);
	/** Imports instances from the native sample's transfer JSON (an object or an array with appId, ingressSecret, name, production, userId). */
	int32 ImportInstances(const FString& Json, FString& OutError);
	void SaveState();

	// ---- shop ----
	static const TArray<FStashShopProduct>& Products();
	void Buy(int32 ProductIndex);
	bool IsBuying() const { return PendingProduct != INDEX_NONE; }
	int32 BuyingIndex() const { return PendingProduct; }
	UTexture2D* Texture(FName Name) const;

	TSharedPtr<FStashSampleStyle> Style;

private:
	// Stash events (bound to UStashSubsystem's delegates).
	UFUNCTION() void HandlePaymentSuccess(FString Order);
	UFUNCTION() void HandlePaymentFailure();
	UFUNCTION() void HandleCardDismissed();
	UFUNCTION() void HandleNetworkError();
	UFUNCTION() void HandleExternalPayment(FString Url);
	UFUNCTION() void HandlePageLoaded(float LoadTimeMs);
	UFUNCTION() void HandleBrowserDismissed();
	UFUNCTION() void HandleQrCodeScanned(FString Content);
	UFUNCTION() void HandleScannerDismissed();
	UFUNCTION() void HandleScannerError(EStashScannerError Error, FString Message);
	UFUNCTION() void HandleBackdropCaptured(TArray<uint8> ImageBytes);

	void Chip(const FString& Text) const;
	void CardEnded(const FString& Text);
	TArray<FStashShopGrant> Grant(const FStashShopProduct& Product);
	static FStashSampleInstance TestInstance();
	void ApplyOrientation() const;
	bool Tick(float DeltaTime);
	void LoadTextures();

	UPROPERTY()
	TObjectPtr<UStashSampleSave> Save;

	UPROPERTY()
	TMap<FName, TObjectPtr<UTexture2D>> Textures;

	TSharedPtr<SStashSampleApp> App;
	FTSTicker::FDelegateHandle TickHandle;
	FString PendingCardUrl;
	FStashCardConfig PendingCardConfig;
	int32 PendingProduct = INDEX_NONE;
	bool bLockLandscape = false;
};

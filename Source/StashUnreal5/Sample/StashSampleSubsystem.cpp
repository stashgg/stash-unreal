// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Sample app: state, actions and Stash events (Stash Native 3.1.0)

#include "StashSampleSubsystem.h"

#include "Dom/JsonObject.h"
#include "HAL/PlatformMisc.h"
#if PLATFORM_ANDROID
#include "Android/AndroidApplication.h"
#include "Android/AndroidJNI.h"
#endif
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "StashBlueprint.h"
#include "StashSubsystem.h"

#include "SStashSampleApp.h"
#include "StashSampleLinks.h"
#include "StashSampleStyle.h"

namespace
{
	FString Shorten(const FString& Text)
	{
		return Text.Len() > 48 ? Text.Left(45) + TEXT("...") : Text;
	}

	const TCHAR* ShopArt[] = {
		TEXT("cards/card_purple"), TEXT("cards/card_yellow"), TEXT("cards/card_green"), TEXT("cards/card_red"),
		TEXT("items/itemSlot_purple"), TEXT("items/itemSlot_yellow"), TEXT("items/itemSlot_green"), TEXT("items/itemSlot_red"),
		TEXT("buttons/button_green"), TEXT("buttons/button_yellow"), TEXT("buttons/button_red"), TEXT("modals/modal_base"),
		TEXT("icons/gem_icon_128px"), TEXT("icons/coin_icon_128px"), TEXT("icons/chestRuby_icon_128px"),
		TEXT("icons/adventure_icon_128px"), TEXT("icons/store_icon_128px"), TEXT("icons/armor_icon_128px"),
		TEXT("icons/tickV1_icon_128px"), TEXT("icons/close_icon_128px"),
		TEXT("brand/stash_logo"), TEXT("brand/stash_wordmark")};

	// The Howling Woods test instance every Stash sample ships as its default, with the native sample's values
	// (MainViewModel.java, ViewController.swift). It is a test instance; no other instance's keys belong in source.
	const TCHAR* TestInstanceName = TEXT("Howling Woods");
	const TCHAR* TestInstanceAppId = TEXT("4fe1c1a4-b136-4187-82f2-61c9983eedf2");
	const TCHAR* TestInstanceSecret = TEXT("VDBsMm5zRU9weHk5RTZ6X0p2Y3hnLVhrMHVvS21QMG5wYTBJcmhHUHdWTV93Y0dDWVluV0hQd1ZYWHRiYWk2UA==");
}

// ============================================================================
// Lifetime
// ============================================================================

void UStashSampleSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UStashSubsystem>();

	Save = Cast<UStashSampleSave>(UGameplayStatics::LoadGameFromSlot(UStashSampleSave::SlotName(), 0));
	if (!Save)
	{
		Save = Cast<UStashSampleSave>(UGameplayStatics::CreateSaveGameObject(UStashSampleSave::StaticClass()));
	}
	if (!Save->bSeededTestInstance)
	{
		// First launch: the test instance comes first and is selected, so links work without typing.
		Save->bSeededTestInstance = true;
		Save->Instances.Insert(TestInstance(), 0);
		Save->SelectedInstanceId = Save->Instances[0].Id;
		SaveState();
	}

	if (UStashSubsystem* Stash = GetGameInstance()->GetSubsystem<UStashSubsystem>())
	{
		Stash->OnPaymentSuccess.AddDynamic(this, &UStashSampleSubsystem::HandlePaymentSuccess);
		Stash->OnPaymentFailure.AddDynamic(this, &UStashSampleSubsystem::HandlePaymentFailure);
		Stash->OnCardDismissed.AddDynamic(this, &UStashSampleSubsystem::HandleCardDismissed);
		Stash->OnNetworkError.AddDynamic(this, &UStashSampleSubsystem::HandleNetworkError);
		Stash->OnExternalPayment.AddDynamic(this, &UStashSampleSubsystem::HandleExternalPayment);
		Stash->OnPageLoaded.AddDynamic(this, &UStashSampleSubsystem::HandlePageLoaded);
		Stash->OnBrowserDismissed.AddDynamic(this, &UStashSampleSubsystem::HandleBrowserDismissed);
		Stash->OnQrCodeScanned.AddDynamic(this, &UStashSampleSubsystem::HandleQrCodeScanned);
		Stash->OnScannerDismissed.AddDynamic(this, &UStashSampleSubsystem::HandleScannerDismissed);
		Stash->OnScannerError.AddDynamic(this, &UStashSampleSubsystem::HandleScannerError);
	}

	// The game viewport appears after the game instance; show the UI on the first tick that has one.
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UStashSampleSubsystem::Tick));
}

void UStashSampleSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	if (App.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(App.ToSharedRef());
	}
	App.Reset();
	Style.Reset();
	Super::Deinitialize();
}

bool UStashSampleSubsystem::Tick(float)
{
	UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient();
	UWorld* World = GetGameInstance()->GetWorld();
	if (!Viewport || !World || !World->HasBegunPlay())
	{
		return true;
	}
	ShowSampleUI();
#if PLATFORM_ANDROID
	ApplyOrientation();
#endif
	return false;
}

void UStashSampleSubsystem::LoadTextures()
{
	for (const TCHAR* Path : ShopArt)
	{
		const FString Name = FPaths::GetCleanFilename(Path);
		const FString Object = FString::Printf(TEXT("/Game/StashSample/Art/%s.%s"), Path, *Name);
		if (UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *Object))
		{
			Textures.Add(FName(*Name), Texture);
		}
	}

	// The shop's sky: a vertical gradient (stash-pay-demoapp FantasyBackground), made at runtime.
	const int32 Height = 256;
	TArray<uint8> Pixels;
	Pixels.SetNumUninitialized(Height * 4);
	const FLinearColor Top = FStashSampleStyle::Rgb(0x7C, 0xC6, 0xFF), Mid = FStashSampleStyle::Rgb(0xB7, 0xE2, 0xFF), Bottom = FStashSampleStyle::Rgb(0xFF, 0xD3, 0xA8);
	for (int32 Y = 0; Y < Height; ++Y)
	{
		const float T = float(Y) / (Height - 1);
		const FLinearColor C = T < 0.55f ? FMath::Lerp(Top, Mid, T / 0.55f) : FMath::Lerp(Mid, Bottom, (T - 0.55f) / 0.45f);
		const FColor S = C.ToFColor(true);
		Pixels[Y * 4 + 0] = S.B;
		Pixels[Y * 4 + 1] = S.G;
		Pixels[Y * 4 + 2] = S.R;
		Pixels[Y * 4 + 3] = 255;
	}
	if (UTexture2D* Sky = UTexture2D::CreateTransient(1, Height, PF_B8G8R8A8, TEXT("StashSampleSky"), Pixels))
	{
		Sky->SRGB = true;
		Sky->UpdateResource();
		Textures.Add("sky", Sky);
	}
}

UTexture2D* UStashSampleSubsystem::Texture(FName Name) const
{
	const TObjectPtr<UTexture2D>* Found = Textures.Find(Name);
	return Found ? Found->Get() : nullptr;
}

void UStashSampleSubsystem::ShowSampleUI()
{
	UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient();
	if (!Viewport || App.IsValid())
	{
		return;
	}
	if (Textures.Num() == 0)
	{
		LoadTextures();
	}
	Style = MakeShared<FStashSampleStyle>(*this);
	App = SNew(SStashSampleApp).Sample(this);
	Viewport->AddViewportWidgetContent(App.ToSharedRef(), 10);

	if (APlayerController* Controller = GetGameInstance()->GetFirstLocalPlayerController())
	{
		// The sample is all UI: no virtual joysticks, touches and clicks go to the widgets.
		Controller->ActivateTouchInterface(nullptr);
		Controller->SetShowMouseCursor(true);
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(App);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Controller->SetInputMode(Mode);
	}
}

// ============================================================================
// Actions: the Stash calls a game makes
// ============================================================================

void UStashSampleSubsystem::OpenCard(const FString& Url)
{
	if (Url.TrimStartAndEnd().IsEmpty())
	{
		Chip(TEXT("No URL"));
		return;
	}
#if PLATFORM_ANDROID
	if (bCaptureBackdrop && CardConfig.OrientationPreference == EStashOrientationPreference::Portrait)
	{
		// Snapshot the game so the rotation to the portrait card shows it instead of a black surface.
		PendingCardUrl = Url;
		PendingCardConfig = CardConfig;
		FOnStashViewportCaptureComplete Done;
		Done.BindDynamic(this, &UStashSampleSubsystem::HandleBackdropCaptured);
		UStashBlueprint::CaptureViewportForAndroidCheckoutBackdrop(this, Done);
		return;
	}
#endif
	UStashBlueprint::OpenCardWithConfig(Url, CardConfig);
}

void UStashSampleSubsystem::HandleBackdropCaptured(TArray<uint8> ImageBytes)
{
	PendingCardConfig.AndroidCheckoutBackdrop = MoveTemp(ImageBytes);
	UStashBlueprint::OpenCardWithConfig(PendingCardUrl, PendingCardConfig);
	PendingCardConfig.AndroidCheckoutBackdrop.Reset();
}

void UStashSampleSubsystem::OpenBrowser(const FString& Url)
{
	if (Url.TrimStartAndEnd().IsEmpty())
	{
		Chip(TEXT("No URL"));
		return;
	}
	UStashBlueprint::SetAndroidKeepAliveEnabled(bKeepAlive);
	UStashBlueprint::SetAndroidKeepAliveConfig(UStashBlueprint::MakeStashKeepAliveConfig(
		TEXT("Payment in progress"), TEXT("Tap to return to the game"), TEXT("")));
	UStashBlueprint::OpenBrowserWithConfig(Url, BrowserConfig);
}

void UStashSampleSubsystem::OpenScanner()
{
	if (!UStashBlueprint::IsScannerAvailable())
	{
		Chip(TEXT("Scanner unavailable (StashCodeLink plugin not enabled)"));
		return;
	}
	UStashBlueprint::OpenScannerWithConfig(ScannerConfig);
}

void UStashSampleSubsystem::GenerateCheckout(TFunction<void(const FString&)> Open)
{
	const FStashSampleInstance* Instance = SelectedInstance();
	if (!Instance)
	{
		Chip(TEXT("Add an instance first (Instances tab)"));
		return;
	}
	TWeakObjectPtr<UStashSampleSubsystem> Self(this);
	StashSampleLinks::RequestCheckoutUrl(*Instance, FStashQuickPayItem(), StashSampleLinks::CurrentPlatform(), MoveTemp(Open),
		[Self](const FString& Error) { if (Self.IsValid()) Self->Chip(TEXT("Checkout link failed: ") + Shorten(Error)); });
}

void UStashSampleSubsystem::GenerateWebshop(TFunction<void(const FString&)> Open)
{
	const FStashSampleInstance* Instance = SelectedInstance();
	if (!Instance)
	{
		Chip(TEXT("Add an instance first (Instances tab)"));
		return;
	}
	TWeakObjectPtr<UStashSampleSubsystem> Self(this);
	// The store page, as the native sample asks for it.
	StashSampleLinks::RequestWebshopUrl(*Instance, TEXT("STORE"), MoveTemp(Open),
		[Self](const FString& Error) { if (Self.IsValid()) Self->Chip(TEXT("Webshop link failed: ") + Shorten(Error)); });
}

void UStashSampleSubsystem::SetLockLandscape(bool bLock)
{
	bLockLandscape = bLock;
	ApplyOrientation();
}

void UStashSampleSubsystem::ApplyOrientation() const
{
	// As in the Unity sample: lock to one landscape orientation, or rotate with the device again.
#if PLATFORM_ANDROID
	// Android rotates like Unity's auto-rotation: with the device, unless the user turned auto-rotate off
	// (ActivityInfo SCREEN_ORIENTATION_FULL_USER = 13, SCREEN_ORIENTATION_LANDSCAPE = 0).
	if (JNIEnv* Env = FAndroidApplication::GetJavaEnv())
	{
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, FJavaWrapper::AndroidThunkJava_SetOrientation, jint(bLockLandscape ? 0 : 13));
	}
#else
	FPlatformMisc::SetAllowedDeviceOrientation(bLockLandscape ? EDeviceScreenOrientation::LandscapeLeft : EDeviceScreenOrientation::FullSensor);
#endif
}

FString UStashSampleSubsystem::SdkVersion() const
{
	const FString Version = UStashBlueprint::GetSdkVersion();
	return Version.IsEmpty() ? TEXT("n/a in the editor") : Version;
}

// ============================================================================
// Events: every Stash callback becomes a chip
// ============================================================================

void UStashSampleSubsystem::HandlePaymentSuccess(FString Order)
{
	CardEnded(Order.IsEmpty() ? TEXT("Payment Success") : TEXT("Payment Success · ") + Shorten(Order));
	if (PendingProduct != INDEX_NONE && App.IsValid())
	{
		const FStashShopProduct& Product = Products()[PendingProduct];
		PendingProduct = INDEX_NONE;
		App->ShowPurchaseResult(true, &Product, Grant(Product), FString());
	}
}

void UStashSampleSubsystem::HandlePaymentFailure()
{
	CardEnded(TEXT("Payment Failure"));
	if (PendingProduct != INDEX_NONE && App.IsValid())
	{
		const FStashShopProduct& Product = Products()[PendingProduct];
		PendingProduct = INDEX_NONE;
		App->ShowPurchaseResult(false, &Product, {}, TEXT("Something went wrong, please try again."));
	}
}

void UStashSampleSubsystem::HandleNetworkError()
{
	CardEnded(TEXT("Network Error"));
	if (PendingProduct != INDEX_NONE && App.IsValid())
	{
		const FStashShopProduct& Product = Products()[PendingProduct];
		PendingProduct = INDEX_NONE;
		App->ShowPurchaseResult(false, &Product, {}, TEXT("Network error reaching the checkout page."));
	}
}

void UStashSampleSubsystem::HandleCardDismissed()
{
	CardEnded(TEXT("Card Dismissed"));
	PendingProduct = INDEX_NONE;
}

void UStashSampleSubsystem::HandleExternalPayment(FString Url)
{
	CardEnded(TEXT("External Payment"));
}

void UStashSampleSubsystem::HandlePageLoaded(float LoadTimeMs)
{
	Chip(FString::Printf(TEXT("Page Loaded · %.0f ms"), LoadTimeMs));
}

void UStashSampleSubsystem::HandleBrowserDismissed()
{
	Chip(TEXT("Browser Dismissed"));
	PendingProduct = INDEX_NONE;
}

void UStashSampleSubsystem::HandleQrCodeScanned(FString Content)
{
	Chip(TEXT("QR Scanned · ") + Shorten(Content));
}

void UStashSampleSubsystem::HandleScannerDismissed()
{
	Chip(TEXT("Scanner Dismissed"));
}

void UStashSampleSubsystem::HandleScannerError(EStashScannerError Error, FString Message)
{
	const UEnum* Enum = StaticEnum<EStashScannerError>();
	Chip(TEXT("Scanner Error · ") + (Enum ? Enum->GetNameStringByValue(int64(Error)) : FString()));
}

void UStashSampleSubsystem::CardEnded(const FString& Text)
{
	Chip(Text);
}

void UStashSampleSubsystem::Chip(const FString& Text) const
{
	UE_LOG(LogTemp, Log, TEXT("[StashSample] %s"), *Text);
	if (App.IsValid())
	{
		App->AddChip(Text);
	}
}

// ============================================================================
// Instances (App ID + ingress secret pairs, saved on the device)
// ============================================================================

FStashSampleInstance* UStashSampleSubsystem::SelectedInstance()
{
	return Save->Instances.FindByPredicate([this](const FStashSampleInstance& I) { return I.Id == Save->SelectedInstanceId; });
}

FStashSampleInstance& UStashSampleSubsystem::AddInstance()
{
	FStashSampleInstance& Instance = Save->Instances.AddDefaulted_GetRef();
	Instance.Id = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Instance.Name = FString::Printf(TEXT("Instance %d"), Save->Instances.Num());
	if (Save->Instances.Num() == 1)
	{
		Save->SelectedInstanceId = Instance.Id;
	}
	SaveState();
	return Instance;
}

void UStashSampleSubsystem::DeleteInstance(const FString& Id)
{
	Save->Instances.RemoveAll([&Id](const FStashSampleInstance& I) { return I.Id == Id; });
	if (Save->Instances.Num() == 0)
	{
		// As in the native sample: deleting the last instance brings the test instance back.
		Save->Instances.Add(TestInstance());
	}
	if (Save->SelectedInstanceId == Id)
	{
		Save->SelectedInstanceId = Save->Instances.Num() > 0 ? Save->Instances[0].Id : FString();
	}
	SaveState();
}

FStashSampleInstance UStashSampleSubsystem::TestInstance()
{
	FStashSampleInstance Instance;
	Instance.Id = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Instance.Name = TestInstanceName;
	Instance.AppId = TestInstanceAppId;
	Instance.Secret = TestInstanceSecret;
	return Instance;
}

void UStashSampleSubsystem::SelectInstance(const FString& Id)
{
	Save->SelectedInstanceId = Id;
	SaveState();
}

int32 UStashSampleSubsystem::ImportInstances(const FString& Json, FString& OutError)
{
	TArray<TSharedPtr<FJsonValue>> Items;
	TSharedPtr<FJsonValue> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json.TrimStartAndEnd()), Root) || !Root.IsValid())
	{
		OutError = TEXT("The clipboard holds no instance JSON");
		return 0;
	}
	if (Root->Type == EJson::Array)
	{
		Items = Root->AsArray();
	}
	else if (Root->Type == EJson::Object)
	{
		const TArray<TSharedPtr<FJsonValue>>* Nested = nullptr;
		if (Root->AsObject()->TryGetArrayField(TEXT("instances"), Nested))
		{
			Items = *Nested;
		}
		else
		{
			Items.Add(Root);
		}
	}
	int32 Added = 0;
	for (const TSharedPtr<FJsonValue>& Item : Items)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		FString AppId, Secret;
		if (!Item.IsValid() || !Item->TryGetObject(Object) || !(*Object)->TryGetStringField(TEXT("appId"), AppId)
			|| !(*Object)->TryGetStringField(TEXT("ingressSecret"), Secret))
		{
			continue;
		}
		FStashSampleInstance& Instance = Save->Instances.AddDefaulted_GetRef();
		Instance.Id = FGuid::NewGuid().ToString(EGuidFormats::Digits);
		Instance.AppId = AppId.TrimStartAndEnd();
		Instance.Secret = Secret.TrimStartAndEnd();
		if (!(*Object)->TryGetStringField(TEXT("name"), Instance.Name) || Instance.Name.IsEmpty())
		{
			Instance.Name = FString::Printf(TEXT("Instance %d"), Save->Instances.Num());
		}
		FString UserId;
		if ((*Object)->TryGetStringField(TEXT("userId"), UserId) && !UserId.IsEmpty())
		{
			Instance.UserId = UserId;
		}
		(*Object)->TryGetBoolField(TEXT("production"), Instance.bProduction);
		if (Save->SelectedInstanceId.IsEmpty() || !SelectedInstance())
		{
			Save->SelectedInstanceId = Instance.Id;
		}
		++Added;
	}
	if (Added == 0)
	{
		OutError = TEXT("No instance with appId and ingressSecret in the clipboard");
	}
	SaveState();
	return Added;
}

void UStashSampleSubsystem::SaveState()
{
	UGameplayStatics::SaveGameToSlot(Save, UStashSampleSave::SlotName(), 0);
}

// ============================================================================
// Shop (stash-pay-demoapp's game store)
// ============================================================================

const TArray<FStashShopProduct>& UStashSampleSubsystem::Products()
{
	static const TArray<FStashShopProduct> List = {
		{TEXT("adventurer_pouch"), TEXT("Adventurer's Pouch"), TEXT("500 Gems + 3 Boosters"), TEXT("4.99"), "gem_icon_128px", "card_purple", "itemSlot_purple", TEXT("IOS")},
		{TEXT("shadow_chest"), TEXT("Shadow Chest"), TEXT("2,500 Gems + Epic Skin"), TEXT("19.99"), "chestRuby_icon_128px", "card_yellow", "itemSlot_yellow", TEXT("IOS")},
		{TEXT("warrior_pass"), TEXT("Warrior's Pass"), TEXT("Season XII Access"), TEXT("9.99"), "adventure_icon_128px", "card_green", "itemSlot_green", TEXT("ANDROID")},
		{TEXT("dragons_hoard"), TEXT("Dragon's Hoard"), TEXT("10,000 Gems + Legendary Set"), TEXT("49.99"), "store_icon_128px", "card_red", "itemSlot_red", TEXT("ANDROID")},
	};
	return List;
}

void UStashSampleSubsystem::Buy(int32 ProductIndex)
{
	if (!Products().IsValidIndex(ProductIndex) || PendingProduct != INDEX_NONE)
	{
		return;
	}
	PendingProduct = ProductIndex;
	const FStashShopProduct& Product = Products()[ProductIndex];
	const FStashSampleInstance* Instance = SelectedInstance();
	if (!Instance || Instance->AppId.IsEmpty() || Instance->Secret.IsEmpty())
	{
		// An instance without credentials buys on the test page, whose buttons report each payment result.
		OpenCard(TEXT("https://test.stashpreview.com/"));
		return;
	}
	FStashQuickPayItem Item;
	Item.Id = Product.Id;
	Item.Name = Product.Name;
	Item.Description = Product.Description;
	Item.PricePerItem = Product.Price;
	TWeakObjectPtr<UStashSampleSubsystem> Self(this);
	StashSampleLinks::RequestCheckoutUrl(*Instance, Item, Product.Platform,
		// The same card and options as the Test tab (Settings tab).
		[Self](const FString& Url) { if (Self.IsValid()) Self->OpenCard(Url); },
		[Self](const FString& Error)
		{
			if (Self.IsValid() && Self->App.IsValid())
			{
				const int32 Index = Self->PendingProduct;
				Self->PendingProduct = INDEX_NONE;
				Self->App->ShowPurchaseResult(false, Products().IsValidIndex(Index) ? &Products()[Index] : nullptr, {},
					TEXT("Checkout link failed: ") + Shorten(Error));
			}
		});
}

// The demo store grants on the client so it runs without a backend. A real game grants on its backend after
// verifying the order; On Payment Success only tells the game to refresh.
TArray<FStashShopGrant> UStashSampleSubsystem::Grant(const FStashShopProduct& Product)
{
	TArray<FStashShopGrant> Granted;
	if (Product.Id == TEXT("adventurer_pouch"))
	{
		Save->Gems += 500;
		Save->Boosters += 3;
		Granted = {{TEXT("500 Gems"), "gem_icon_128px"}, {TEXT("3 Boosters"), "coin_icon_128px"}};
	}
	else if (Product.Id == TEXT("shadow_chest"))
	{
		Save->Gems += 2500;
		Save->OwnedSkins.Add(TEXT("Epic Skin"));
		Granted = {{TEXT("2,500 Gems"), "gem_icon_128px"}, {TEXT("Epic Skin"), "armor_icon_128px"}};
	}
	else if (Product.Id == TEXT("warrior_pass"))
	{
		Save->bBattlePass = true;
		Granted = {{TEXT("Season XII Access"), "adventure_icon_128px"}};
	}
	else if (Product.Id == TEXT("dragons_hoard"))
	{
		Save->Gems += 10000;
		Save->LegendarySets += 1;
		Granted = {{TEXT("10,000 Gems"), "gem_icon_128px"}, {TEXT("Legendary Set"), "store_icon_128px"}};
	}
	SaveState();
	return Granted;
}

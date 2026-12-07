// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Sample app UI (Stash Native 3.0.0)

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

#include "StashSampleSubsystem.h"

class SVerticalBox;
class SEditableTextBox;
struct FStashSampleStyle;

/**
 * The sample's screens, laid out like the stash-unity test app and the native sample apps: a toolbar, the
 * Test, Settings, Instances and Shop tabs, option sub-screens, and callback chips over everything.
 */
class SStashSampleApp : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SStashSampleApp) {}
		SLATE_ARGUMENT(UStashSampleSubsystem*, Sample)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SStashSampleApp() override;

	/** A timestamped row under the toolbar; tap to dismiss, gone after six seconds. */
	void AddChip(const FString& Text);

	/** The shop's purchase result dialog. */
	void ShowPurchaseResult(bool bSuccess, const FStashShopProduct* Product, const TArray<FStashShopGrant>& Granted, const FString& Message);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual void Tick(const FGeometry& Geometry, const double CurrentTime, const float DeltaTime) override;
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;

private:
	enum class EScreen : uint8 { Test, Settings, Instances, Shop, CardOptions, BrowserOptions, ScannerOptions, InstanceEdit, Count };

	struct FScreenInfo
	{
		FText Title;
		EScreen Parent;   // Count for top-level tabs
		FText Action;     // empty for none
		bool bDestructive;
	};
	static const FScreenInfo& Info(EScreen Screen);

	void Show(EScreen Screen);
	void Back();
	void ToolbarAction();
	EScreen Tab() const;

	// Building blocks.
	TSharedRef<SWidget> Toolbar();
	TSharedRef<SWidget> TabBar();
	TSharedRef<SWidget> Block(const FText& Title, TSharedRef<SWidget> Content) const;
	TSharedRef<SWidget> Columns(TSharedRef<SWidget> Left, TSharedRef<SWidget> Right) const;
	TSharedRef<SWidget> Scroll(TSharedRef<SWidget> Content) const;
	TSharedRef<SWidget> MakeButton(const FText& Label, TFunction<void()> OnClick, const FButtonStyle* ButtonStyle = nullptr, const FLinearColor* TextColor = nullptr) const;
	TSharedRef<SWidget> NavRow(const FText& Label, EScreen Target);
	TSharedRef<SWidget> ToggleRow(const FText& Label, TFunction<bool()> Get, TFunction<void(bool)> Set) const;
	TSharedRef<SWidget> SliderRow(const FText& Label, float Min, float Max, TFunction<float()> Get, TFunction<void(float)> Set) const;
	TSharedRef<SWidget> FieldRow(const FText& Label, TFunction<FString()> Get, TFunction<void(const FString&)> Set, bool bPassword = false) const;
	TSharedRef<SWidget> InfoRow(const FText& Label, const FText& Value) const;
	TSharedRef<SWidget> Divider() const;
	TSharedRef<SWidget> UrlRow(TSharedPtr<SEditableTextBox>& OutField, TFunction<void()> OnOpen);

	// Screens.
	TSharedRef<SWidget> TestScreen();
	TSharedRef<SWidget> SettingsScreen();
	TSharedRef<SWidget> InstancesScreen();
	TSharedRef<SWidget> CardOptionsScreen();
	TSharedRef<SWidget> BrowserOptionsScreen();
	TSharedRef<SWidget> ScannerOptionsScreen();
	TSharedRef<SWidget> InstanceEditScreen();
	TSharedRef<SWidget> ScannerForm();
	TSharedRef<SWidget> InstanceForm();
	TSharedRef<SWidget> ShopScreen();
	TSharedRef<SWidget> ShopCard(int32 Index);
	TSharedRef<SWidget> ShopCounter(FName Icon, TFunction<int32()> Count) const;
	TSharedRef<SWidget> ShopSettingsDialog();
	TSharedRef<SWidget> ShopResultDialog();
	TSharedRef<SWidget> ShopOption(const FText& Title, const FText& Description, bool bBrowser);
	TSharedRef<SWidget> ModalFrame(const FText& Title, TSharedRef<SWidget> Content, float Width, float Height) const;

	void RefreshInstances();
	/** Safe area padding in Slate units (iOS: from UIKit; elsewhere SSafeZone does it). */
	FMargin SafePadding(bool bTop, bool bBottom) const;
	TSharedRef<SWidget> SafeArea(TSharedRef<SWidget> Content, bool bTop = true, bool bBottom = true) const;
	void RefreshChips();

	TWeakObjectPtr<UStashSampleSubsystem> Sample;
	TSharedPtr<FStashSampleStyle> Style;
	EScreen Current = EScreen::Test;
	FString EditingId;
	TSharedPtr<class SBox> ScannerHost;
	TSharedPtr<class SBox> InstanceHost;

	TSharedPtr<SEditableTextBox> CheckoutUrl;
	TSharedPtr<SEditableTextBox> BrowserUrl;
	TSharedPtr<SVerticalBox> InstanceList;
	TSharedPtr<SVerticalBox> ChipBox;

	struct FChip
	{
		FString Text;
		FString Time;
		uint32 Id;
	};
	TArray<FChip> Chips;
	uint32 NextChipId = 1;
	float LayoutScale = 1.f;
	double NextSafeAreaRefresh = 0;

	// Shop dialogs.
	bool bShopSettings = false;
	bool bShopResult = false;
	bool bResultSuccess = false;
	FString ResultTitle;
	FString ResultMessage;
	FName ResultIcon;
	TArray<FStashShopGrant> ResultGrants;
	TSharedPtr<SVerticalBox> ResultGrantBox;
};

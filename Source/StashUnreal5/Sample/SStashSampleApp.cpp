// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Sample app UI (Stash Native 3.1.0)

#include "SStashSampleApp.h"

#include "HAL/PlatformApplicationMisc.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SSafeZone.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#include "SStashSampleGrid.h"
#include "StashSampleSafeArea.h"
#include "StashSampleStyle.h"

#define LOCTEXT_NAMESPACE "StashSample"

using St = FStashSampleStyle;

namespace
{
	const TCHAR* DefaultUrl = TEXT("https://test.stashpreview.com/");
	constexpr int32 MaxChips = 5;
	constexpr float ChipSeconds = 6.f;
	// Screen gutter (scroll padding plus column padding) and the content width from which screens use two
	// columns: landscape phones and tablets; portrait tablets stack them like phones.
	constexpr float Gutter = 20.f;
	// Content width in units from which blocks flow into two columns, as in the Unity sample: above every portrait
	// width (a portrait tablet is 600 units wide), so only landscape screens get columns.
	constexpr float TwoColumnMinWidth = 640.f;
	// iPhones squarer than this (the iPhone Duo, folded and unfolded) show the sample in a regular iPhone's shape,
	// 390 x 844 points, centered with black around it. The sample is laid out for phones and tablets only.
	constexpr float SquareAspect = 1.6f;
	constexpr float PhoneShort = 390.f;
	constexpr float PhoneLong = 844.f;
	// Shop cards at the landscape phone size, in the demo store's 0.72 aspect; the shop scale sizes them per screen.
	constexpr float CardHeight = 224.f;
	constexpr float CardWidth = 161.f;
	constexpr float CardGap = 16.f;
	constexpr float TabBarHeight = 47.f;
	constexpr float ShopBarHeight = 58.f;
	constexpr float ShopFooterHeight = 34.f;

	TSharedRef<STextBlock> Label(const FText& Text, float Px, const FLinearColor& Color, bool bBold = false)
	{
		return SNew(STextBlock).Text(Text).Font(St::Font(Px, bBold)).ColorAndOpacity(Color);
	}

	/** Text with a dark drop shadow, as on the demo store's cards and dialogs. */
	TSharedRef<STextBlock> GameLabel(const FText& Text, float Px, const FLinearColor& Color = FLinearColor::White)
	{
		return SNew(STextBlock).Text(Text).Font(St::Font(Px, true)).ColorAndOpacity(Color)
			.ShadowOffset(FVector2D(0, St::S(1.5f))).ShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.55f))
			.Justification(ETextJustify::Center);
	}

	bool IsAndroid() { return PLATFORM_ANDROID != 0; }
	bool IsIOS() { return PLATFORM_IOS != 0; }
	bool IsMobile() { return IsAndroid() || IsIOS(); }
}

// ============================================================================
// Screens and navigation
// ============================================================================

const SStashSampleApp::FScreenInfo& SStashSampleApp::Info(EScreen Screen)
{
	static const FScreenInfo Infos[] = {
		{LOCTEXT("Test", "Test"), EScreen::Count, FText::GetEmpty(), false},
		{LOCTEXT("Settings", "Settings"), EScreen::Count, FText::GetEmpty(), false},
		{LOCTEXT("Instances", "Instances"), EScreen::Count, LOCTEXT("Add", "Add"), false},
		{LOCTEXT("Shop", "Sample Shop"), EScreen::Count, FText::GetEmpty(), false},
		{LOCTEXT("CardOptions", "Card options"), EScreen::Settings, LOCTEXT("Reset", "Reset"), false},
		{LOCTEXT("BrowserOptions", "Browser options"), EScreen::Settings, FText::GetEmpty(), false},
		{LOCTEXT("ScannerOptions", "QR Code scan options"), EScreen::Settings, LOCTEXT("Reset", "Reset"), false},
		{LOCTEXT("EditInstance", "Edit Instance"), EScreen::Instances, LOCTEXT("Delete", "Delete"), true},
	};
	return Infos[int32(Screen)];
}

SStashSampleApp::EScreen SStashSampleApp::Tab() const
{
	const EScreen Parent = Info(Current).Parent;
	return Parent == EScreen::Count ? Current : Parent;
}

void SStashSampleApp::Show(EScreen Screen)
{
	Current = Screen;
	if (Screen == EScreen::Instances)
	{
		RefreshInstances();
	}
	if (Screen == EScreen::InstanceEdit && InstanceHost.IsValid())
	{
		InstanceHost->SetContent(InstanceForm());
	}
}

void SStashSampleApp::Back()
{
	if (bShopResult)
	{
		bShopResult = false;
		return;
	}
	const EScreen Parent = Info(Current).Parent;
	if (Parent != EScreen::Count)
	{
		Show(Parent);
	}
}

FReply SStashSampleApp::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	if (KeyEvent.GetKey() == EKeys::Android_Back || KeyEvent.GetKey() == EKeys::Escape)
	{
		Back();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

void SStashSampleApp::ToolbarAction()
{
	UStashSampleSubsystem* S = Sample.Get();
	if (!S)
	{
		return;
	}
	switch (Current)
	{
	case EScreen::Instances:
		EditingId = S->AddInstance().Id;
		Show(EScreen::InstanceEdit);
		break;
	case EScreen::CardOptions:
		S->CardConfig = FStashCardConfig();
		S->bCaptureBackdrop = false;
		break;
	case EScreen::ScannerOptions:
		S->ScannerConfig = FStashScannerConfig();
		if (ScannerHost.IsValid())
		{
			ScannerHost->SetContent(ScannerForm());
		}
		break;
	case EScreen::InstanceEdit:
		S->DeleteInstance(EditingId);
		EditingId.Reset();
		Show(EScreen::Instances);
		break;
	default:
		break;
	}
}

// ============================================================================
// Construction
// ============================================================================

void SStashSampleApp::Construct(const FArguments& InArgs)
{
	Sample = InArgs._Sample;
	Style = Sample->Style;

	TSharedRef<SWidgetSwitcher> Screens = SNew(SWidgetSwitcher)
		.WidgetIndex_Lambda([this] { return int32(Current); });
	Screens->AddSlot()[TestScreen()];
	Screens->AddSlot()[SettingsScreen()];
	Screens->AddSlot()[InstancesScreen()];
	Screens->AddSlot()[ShopScreen()];
	Screens->AddSlot()[CardOptionsScreen()];
	Screens->AddSlot()[BrowserOptionsScreen()];
	Screens->AddSlot()[ScannerOptionsScreen()];
	Screens->AddSlot()[InstanceEditScreen()];

	ChildSlot
	[
		SNew(SOverlay)
		// Black around the phone-shaped area on square iPhones (UpdateFrame).
		+ SOverlay::Slot()
		[
			SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FLinearColor::Black)
			.Visibility_Lambda([this] { return bFramed ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).Clipping(EWidgetClipping::ClipToBounds)
			.WidthOverride_Lambda([this] { return AreaSize.X > 0 ? FOptionalSize(float(AreaSize.X)) : FOptionalSize(); })
			.HeightOverride_Lambda([this] { return AreaSize.Y > 0 ? FOptionalSize(float(AreaSize.Y)) : FOptionalSize(); })
			[
				// One scale for the whole sample, from the size of its area (UpdateLayout).
				SNew(SDPIScaler).DPIScale_Lambda([this] { return Scale; })
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
						SNew(SImage).Image(&Style->BackgroundBrush)
					]
					// The shop's sky and hills reach the screen edges, under the safe area.
					+ SOverlay::Slot()
					[
						ShopBackground()
					]
					// Bar backgrounds reach the screen edges; the bars' content stays inside the safe area.
					+ SOverlay::Slot()
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SBox).HeightOverride_Lambda([this] { return Current == EScreen::Shop ? SafePadding(true, true).Top : St::S(48) + SafePadding(true, true).Top; })
							.Visibility(EVisibility::HitTestInvisible)
							[
								// The shop's top bar continues up under the status bar in its own colour.
								SNew(SImage).Image_Lambda([this] { return Current == EScreen::Shop ? &Style->ShopBarFill : &Style->BarBrush; })
							]
						]
						+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SSpacer)]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SBox).Visibility(EVisibility::HitTestInvisible)
							.HeightOverride_Lambda([this] { return St::S(TabBarHeight) + SafePadding(true, true).Bottom; })
							[
								SNew(SImage).Image(&Style->BarBrush)
							]
						]
					]
					+ SOverlay::Slot()
					[
						SafeArea(
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()[Toolbar()]
							+ SVerticalBox::Slot().FillHeight(1.f)[Screens]
							+ SVerticalBox::Slot().AutoHeight()[TabBar()])
					]
					// Callback chips, over everything: full content width on narrow screens, centered half width on wide ones.
					+ SOverlay::Slot().VAlign(VAlign_Top).HAlign(HAlign_Center).Padding(FMargin(0, St::S(54), 0, 0))
					[
						SafeArea(
							SNew(SBox).WidthOverride_Lambda([this] { return St::S(bWide ? ContentWidth() / 2.f : ContentWidth()); })
							[
								SAssignNew(ChipBox, SVerticalBox)
							], true, false)
					]
				]
			]
		]
	];
}

SStashSampleApp::~SStashSampleApp() = default;

void SStashSampleApp::Tick(const FGeometry& Geometry, const double CurrentTime, const float DeltaTime)
{
	SCompoundWidget::Tick(Geometry, CurrentTime, DeltaTime);
	LayoutScale = FMath::Max(Geometry.Scale, 0.01f);
	UpdateFrame(FVector2D(Geometry.GetLocalSize()));
	UpdateLayout(AreaSize);
	// Chips count down only while the game shows: on Android the game pauses behind the checkout, and the
	// first frame after it would otherwise expire every chip that arrived meanwhile.
	const float Step = FMath::Min(DeltaTime, 0.1f);
	for (FChip& Chip : Chips)
	{
		Chip.Remaining -= Step;
	}
	if (Chips.RemoveAll([](const FChip& C) { return C.Remaining <= 0.f; }) > 0)
	{
		RefreshChips();
	}
	// The insets change with rotation and settle after the window appears; re-read them a few times a second.
	if (StashSampleSafeArea::IsNative() && CurrentTime >= NextSafeAreaRefresh)
	{
		StashSampleSafeArea::Refresh();
		NextSafeAreaRefresh = CurrentTime + 0.25;
	}
}

void SStashSampleApp::UpdateFrame(const FVector2D& Size)
{
	const double Short = FMath::Min(Size.X, Size.Y);
	bFramed = StashSampleSafeArea::IsPhone() && Short > 1.0 && FMath::Max(Size.X, Size.Y) / Short < SquareAspect;
	AreaSize = Size;
	if (bFramed)
	{
		// The largest regular-iPhone shape that fits, turned with the screen.
		const double Aspect = Size.X > Size.Y ? PhoneLong / PhoneShort : PhoneShort / PhoneLong;
		AreaSize.X = FMath::Min(Size.X, Size.Y * Aspect);
		AreaSize.Y = AreaSize.X / Aspect;
	}
	const FVector2D Side = (Size - AreaSize) * 0.5;
	FrameMargin = FMargin(float(Side.X), float(Side.Y));
}

void SStashSampleApp::UpdateLayout(const FVector2D& Size)
{
	if (Size.X <= 1.0 || Size.Y <= 1.0)
	{
		return;
	}
	// One unit is a fraction of the short screen side, as in the Unity sample: on phones 1/390 in portrait and
	// 1/470 in landscape, on tablets (squarer than 1.6:1) 1/600 and 1/700. The screens are written in these units.
	bLandscape = Size.X > Size.Y;
	const float Short = float(FMath::Min(Size.X, Size.Y));
	const bool bTablet = float(FMath::Max(Size.X, Size.Y)) / Short < 1.6f;
	const float Reference = bTablet ? (bLandscape ? 700.f : 600.f) : (bLandscape ? 470.f : 390.f);
	Scale = Short / (Reference * St::Unit);
	ScreenUnits = Size / (St::Unit * Scale);
	bWide = ContentWidth() >= TwoColumnMinWidth;

	// Shop: four cards in a row in landscape (about 47% of the screen height, at most 70% of its width), a 2 x 2
	// grid across the width in portrait; always with room for the top bar and the footnote.
	const FMargin Safe = SafePadding(true, true) * (1.f / St::Unit);
	const float Width = float(ScreenUnits.X) - Safe.Left - Safe.Right;
	const float Height = float(ScreenUnits.Y) - Safe.Top - Safe.Bottom - TabBarHeight;
	const float Chrome = ShopBarHeight + ShopFooterHeight + 2.f * CardGap;
	const float Fit = bLandscape
		? FMath::Min(0.47f * float(ScreenUnits.Y) / CardHeight, 0.70f * Width / (4.f * CardWidth + 3.f * CardGap))
		: 0.86f * Width / (2.f * CardWidth + CardGap);
	const float Rows = bLandscape ? CardHeight : 2.f * CardHeight + CardGap;
	ShopScale = FMath::Max(0.2f, FMath::Min(Fit, Height / (Rows + Chrome)));
}

float SStashSampleApp::ContentWidth() const
{
	const FMargin Safe = SafePadding(false, false) * (1.f / St::Unit);
	return FMath::Max(0.f, float(ScreenUnits.X) - Safe.Left - Safe.Right - 2.f * Gutter);
}

FMargin SStashSampleApp::SafePadding(bool bTop, bool bBottom) const
{
	// Pixels to the scaled Slate units the screens are laid out in. Around a phone-shaped area, an inset counts
	// only where it reaches into the area.
	const FMargin Screen = StashSampleSafeArea::PixelInsets();
	const FMargin Frame = FrameMargin * LayoutScale;
	const FMargin Pixels(FMath::Max(0.f, Screen.Left - Frame.Left), FMath::Max(0.f, Screen.Top - Frame.Top),
		FMath::Max(0.f, Screen.Right - Frame.Right), FMath::Max(0.f, Screen.Bottom - Frame.Bottom));
	const float PerUnit = LayoutScale * Scale;
	return FMargin(Pixels.Left / PerUnit, bTop ? Pixels.Top / PerUnit : 0.f,
		Pixels.Right / PerUnit, bBottom ? Pixels.Bottom / PerUnit : 0.f);
}

TSharedRef<SWidget> SStashSampleApp::SafeArea(TSharedRef<SWidget> Content, bool bTop, bool bBottom) const
{
	if (StashSampleSafeArea::IsNative())
	{
		return SNew(SBox).Padding_Lambda([this, bTop, bBottom] { return SafePadding(bTop, bBottom); })[Content];
	}
	return SNew(SSafeZone).PadTop(bTop).PadBottom(bBottom)[Content];
}

// ============================================================================
// Chrome: toolbar, tab bar, chips
// ============================================================================

TSharedRef<SWidget> SStashSampleApp::Toolbar()
{
	const FLinearColor Accent = St::Accent();
	return SNew(SBorder)
		.BorderImage(&Style->BarBrush)
		.Padding(FMargin(St::S(12), 0))
		.Visibility_Lambda([this] { return Current == EScreen::Shop ? EVisibility::Collapsed : EVisibility::Visible; })
		[
			SNew(SBox).HeightOverride(St::S(48))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(St::S(40)).HeightOverride(St::S(40))
					.Visibility_Lambda([this] { return Info(Current).Parent != EScreen::Count ? EVisibility::Visible : EVisibility::Collapsed; })
					[
						SNew(SButton).ButtonStyle(&Style->Toolbar).HAlign(HAlign_Center).VAlign(VAlign_Center)
						.OnClicked_Lambda([this] { Back(); return FReply::Handled(); })
						[
							Label(FText::FromString(TEXT("<")), 22, Accent, true)
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0, 0, St::S(10), 0))
				[
					SNew(SBox).WidthOverride(St::S(24)).HeightOverride(St::S(24))
					.Visibility_Lambda([this] { return Info(Current).Parent == EScreen::Count ? EVisibility::Visible : EVisibility::Collapsed; })
					[
						SNew(SImage).Image(Style->Image("stash_logo"))
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(St::Font(16, true)).ColorAndOpacity(St::Text())
					.Text_Lambda([this] { return Info(Current).Title; })
				]
				// Instances: paste instances exported from the native sample (its transfer JSON).
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(St::S(12), 0, 0, 0))
				[
					SNew(SBox).HeightOverride(St::S(36))
					.Visibility_Lambda([this] { return Current == EScreen::Instances ? EVisibility::Visible : EVisibility::Collapsed; })
					[
						SNew(SButton).ButtonStyle(&Style->Action).VAlign(VAlign_Center).ContentPadding(FMargin(St::S(16), 0))
						.OnClicked_Lambda([this]
						{
							FString Clipboard, Error;
							FPlatformApplicationMisc::ClipboardPaste(Clipboard);
							const int32 Added = Sample.IsValid() ? Sample->ImportInstances(Clipboard, Error) : 0;
							AddChip(Added > 0 ? FString::Printf(TEXT("Imported %d instance(s)"), Added) : Error);
							RefreshInstances();
							return FReply::Handled();
						})
						[
							Label(LOCTEXT("Paste", "Paste"), 15, Accent, true)
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(St::S(12), 0, 0, 0))
				[
					SNew(SBox).HeightOverride(St::S(36))
					.Visibility_Lambda([this] { return Info(Current).Action.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
					[
						// Two buttons because a Slate button's style is not an attribute: Add / Reset, and the red Delete.
						SNew(SOverlay)
						+ SOverlay::Slot()
						[
							SNew(SButton).VAlign(VAlign_Center).ContentPadding(FMargin(St::S(16), 0)).ButtonStyle(&Style->Action)
							.Visibility_Lambda([this] { return Info(Current).bDestructive ? EVisibility::Collapsed : EVisibility::Visible; })
							.OnClicked_Lambda([this] { ToolbarAction(); return FReply::Handled(); })
							[
								SNew(STextBlock).Font(St::Font(15, true)).ColorAndOpacity(St::Accent())
								.Text_Lambda([this] { return Info(Current).Action; })
							]
						]
						+ SOverlay::Slot()
						[
							SNew(SButton).VAlign(VAlign_Center).ContentPadding(FMargin(St::S(16), 0)).ButtonStyle(&Style->Destructive)
							.Visibility_Lambda([this] { return Info(Current).bDestructive ? EVisibility::Visible : EVisibility::Collapsed; })
							.OnClicked_Lambda([this] { ToolbarAction(); return FReply::Handled(); })
							[
								SNew(STextBlock).Font(St::Font(15, true)).ColorAndOpacity(St::Danger())
								.Text_Lambda([this] { return Info(Current).Action; })
							]
						]
					]
				]
			]
		];
}

TSharedRef<SWidget> SStashSampleApp::TabBar()
{
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (const EScreen Screen : {EScreen::Test, EScreen::Settings, EScreen::Shop, EScreen::Instances})
	{
		Row->AddSlot().FillWidth(1.f)
		[
			SNew(SButton).ButtonStyle(&Style->Nav).HAlign(HAlign_Center).VAlign(VAlign_Center)
			.OnClicked_Lambda([this, Screen] { bShopResult = false; Show(Screen); return FReply::Handled(); })
			[
				SNew(STextBlock).Text(Info(Screen).Title).Font_Lambda([this] { return St::Font(bWide ? 15 : 13, true); })
				.ColorAndOpacity_Lambda([this, Screen] { return FSlateColor(Tab() == Screen ? St::Accent() : St::Muted()); })
			]
		];
	}
	return SNew(SBorder).BorderImage(&Style->BarBrush).Padding(0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(1)[SNew(SImage).Image(&Style->DividerBrush)]]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(St::S(46))[Row]]
		];
}

void SStashSampleApp::AddChip(const FString& Text)
{
	// The shop has its own dialogs; keep its screen calm.
	if (Current == EScreen::Shop)
	{
		return;
	}
	Chips.Insert({Text, FDateTime::Now().ToString(TEXT("%H:%M:%S")), NextChipId++, ChipSeconds}, 0);
	if (Chips.Num() > MaxChips)
	{
		Chips.SetNum(MaxChips);
	}
	RefreshChips();
}

void SStashSampleApp::RefreshChips()
{
	if (!ChipBox.IsValid())
	{
		return;
	}
	ChipBox->ClearChildren();
	for (const FChip& Chip : Chips)
	{
		const uint32 Id = Chip.Id;
		ChipBox->AddSlot().AutoHeight().Padding(FMargin(0, 0, 0, St::S(6)))
		[
			SNew(SButton).ButtonStyle(&Style->Plain).ContentPadding(0)
			.OnClicked_Lambda([this, Id] { Chips.RemoveAll([Id](const FChip& C) { return C.Id == Id; }); RefreshChips(); return FReply::Handled(); })
			[
				SNew(SBorder).BorderImage(&Style->ChipBrush).Padding(FMargin(St::S(14), St::S(10)))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(FText::FromString(Chip.Text)).Font(St::Font(14)).ColorAndOpacity(FLinearColor::White)
						.AutoWrapText(true)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(St::S(10), 0, 0, 0))
					[
						Label(FText::FromString(Chip.Time), 12, FLinearColor(1, 1, 1, 0.8f))
					]
				]
			]
		];
	}
}

// ============================================================================
// Building blocks
// ============================================================================

TSharedRef<SWidget> SStashSampleApp::Block(const FText& Title, TSharedRef<SWidget> Content) const
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(St::S(6), St::S(10), St::S(6), St::S(4)))
		[
			Label(Title, 12, St::Muted(), true)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBorder).BorderImage(&Style->SectionBrush).Padding(FMargin(St::S(14), St::S(4)))
			[
				Content
			]
		];
}

TSharedRef<SWidget> SStashSampleApp::Columns(TSharedRef<SWidget> Left, TSharedRef<SWidget> Right) const
{
	// Two columns on wide screens, one below the other on narrow ones; switches as the screen rotates.
	TSharedRef<SStashSampleGrid> Grid = SNew(SStashSampleGrid).Columns_Lambda([this] { return bWide ? 2 : 1; });
	Grid->AddCell(SNew(SBox).Padding(FMargin(St::S(8), 0))[Left]);
	Grid->AddCell(SNew(SBox).Padding(FMargin(St::S(8), 0))[Right]);
	return Grid;
}

TSharedRef<SWidget> SStashSampleApp::Scroll(TSharedRef<SWidget> Content) const
{
	return SNew(SScrollBox)
		.ScrollBarVisibility(EVisibility::Collapsed)
		+ SScrollBox::Slot().Padding(FMargin(St::S(12), St::S(4), St::S(12), St::S(24)))
		[
			Content
		];
}

TSharedRef<SWidget> SStashSampleApp::MakeButton(const FText& Text, TFunction<void()> OnClick, const FButtonStyle* ButtonStyle, const FLinearColor* TextColor) const
{
	return SNew(SBox).HeightOverride(St::S(42)).Padding(FMargin(0, St::S(5)))
		[
			SNew(SButton).ButtonStyle(ButtonStyle ? ButtonStyle : &Style->Button).HAlign(HAlign_Center).VAlign(VAlign_Center)
			.OnClicked_Lambda([OnClick] { OnClick(); return FReply::Handled(); })
			[
				Label(Text, 15, TextColor ? *TextColor : St::Text(), true)
			]
		];
}

TSharedRef<SWidget> SStashSampleApp::Divider() const
{
	return SNew(SBox).HeightOverride(1)[SNew(SImage).Image(&Style->DividerBrush)];
}

TSharedRef<SWidget> SStashSampleApp::NavRow(const FText& Text, EScreen Target)
{
	return SNew(SBox).HeightOverride(St::S(48))
		[
			SNew(SButton).ButtonStyle(&Style->Nav).VAlign(VAlign_Center).ContentPadding(FMargin(St::S(4), 0))
			.OnClicked_Lambda([this, Target] { Show(Target); return FReply::Handled(); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)[Label(Text, 15, St::Text())]
				+ SHorizontalBox::Slot().AutoWidth()[Label(FText::FromString(TEXT(">")), 15, St::Muted(), true)]
			]
		];
}

TSharedRef<SWidget> SStashSampleApp::ToggleRow(const FText& Text, TFunction<bool()> Get, TFunction<void(bool)> Set) const
{
	return SNew(SBox).MinDesiredHeight(St::S(46))
		[
			SNew(SButton).ButtonStyle(&Style->Plain).VAlign(VAlign_Center).ContentPadding(FMargin(St::S(2), St::S(6)))
			.OnClicked_Lambda([Get, Set] { Set(!Get()); return FReply::Handled(); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(Text).Font(St::Font(15)).ColorAndOpacity(St::Text()).AutoWrapText(true)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(St::S(10), 0, 0, 0))
				[
					SNew(SBox).WidthOverride(St::S(48)).HeightOverride(St::S(28))
					[
						SNew(SBorder).Padding(St::S(3))
						.BorderImage_Lambda([this, Get] { return Get() ? &Style->SwitchOnBrush : &Style->SwitchOffBrush; })
						[
							// The knob sits right when on: the collapsed spacer takes no room.
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f)
							[
								SNew(SSpacer).Visibility_Lambda([Get] { return Get() ? EVisibility::Visible : EVisibility::Collapsed; })
							]
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SNew(SBox).WidthOverride(St::S(22)).HeightOverride(St::S(22))[SNew(SImage).Image(&Style->KnobBrush)]
							]
							+ SHorizontalBox::Slot().FillWidth(1.f)
							[
								SNew(SSpacer).Visibility_Lambda([Get] { return Get() ? EVisibility::Collapsed : EVisibility::Visible; })
							]
						]
					]
				]
			]
		];
}

TSharedRef<SWidget> SStashSampleApp::SliderRow(const FText& Text, float Min, float Max, TFunction<float()> Get, TFunction<void(float)> Set) const
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, St::S(8), 0, 0))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[Label(Text, 15, St::Text())]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(STextBlock).Font(St::Font(15, true)).ColorAndOpacity(St::Accent())
				.Text_Lambda([Get] { return FText::AsNumber(FMath::RoundToInt(Get())); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, St::S(2), 0, St::S(8)))
		[
			SNew(SBox).HeightOverride(St::S(32))
			[
				SNew(SSlider).Style(&Style->Slider).MinValue(Min).MaxValue(Max).StepSize(1.f)
				.Value_Lambda([Get] { return Get(); })
				.OnValueChanged_Lambda([Set](float V) { Set(FMath::RoundToFloat(V)); })
			]
		];
}

TSharedRef<SWidget> SStashSampleApp::FieldRow(const FText& Text, TFunction<FString()> Get, TFunction<void(const FString&)> Set, bool bPassword) const
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, St::S(8), 0, St::S(4)))
		[
			Label(Text, 13, St::Muted(), true)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, 0, 0, St::S(8)))
		[
			SNew(SEditableTextBox).Style(&Style->Field).Font(St::Font(15)).IsPassword(bPassword)
			.Text(FText::FromString(Get()))
			.OnTextChanged_Lambda([Set](const FText& V) { Set(V.ToString()); })
		];
}

TSharedRef<SWidget> SStashSampleApp::InfoRow(const FText& Text, const FText& Value) const
{
	return SNew(SBox).MinDesiredHeight(St::S(46)).VAlign(VAlign_Center)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[Label(Text, 15, St::Text())]
			+ SHorizontalBox::Slot().AutoWidth()[Label(Value, 15, St::Muted())]
		];
}

TSharedRef<SWidget> SStashSampleApp::UrlRow(TSharedPtr<SEditableTextBox>& OutField, TFunction<void()> OnOpen)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(FMargin(0, St::S(10), 0, St::S(4)))
		[
			SAssignNew(OutField, SEditableTextBox).Style(&Style->Field).Font(St::Font(15)).Text(FText::FromString(DefaultUrl))
			.VirtualKeyboardType(EKeyboardType::Keyboard_Web)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(St::S(10), St::S(10), 0, St::S(4)))
		[
			SNew(SBox).WidthOverride(St::S(88)).HeightOverride(St::S(44))
			[
				SNew(SButton).ButtonStyle(&Style->Primary).HAlign(HAlign_Center).VAlign(VAlign_Center)
				.OnClicked_Lambda([OnOpen] { OnOpen(); return FReply::Handled(); })
				[
					Label(LOCTEXT("Open", "Open"), 15, St::Text(), true)
				]
			]
		];
}

// ============================================================================
// Test, Settings and options
// ============================================================================

TSharedRef<SWidget> SStashSampleApp::TestScreen()
{
	TWeakObjectPtr<UStashSampleSubsystem> S = Sample;
	TSharedRef<SWidget> CardBlock = Block(LOCTEXT("CheckoutCard", "CHECKOUT CARD"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[UrlRow(CheckoutUrl, [this, S] { if (S.IsValid()) S->OpenCard(CheckoutUrl->GetText().ToString()); })]
		+ SVerticalBox::Slot().AutoHeight()[MakeButton(LOCTEXT("GenerateCheckout", "Generate Checkout"), [this, S]
		{
			if (!S.IsValid()) return;
			TWeakPtr<SEditableTextBox> Field = CheckoutUrl;
			S->GenerateCheckout([S, Field](const FString& Url)
			{
				if (TSharedPtr<SEditableTextBox> F = Field.Pin()) F->SetText(FText::FromString(Url));
				if (S.IsValid()) S->OpenCard(Url);
			});
		})]);

	TSharedRef<SWidget> BrowserBlock = Block(LOCTEXT("Browser", "BROWSER"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[UrlRow(BrowserUrl, [this, S] { if (S.IsValid()) S->OpenBrowser(BrowserUrl->GetText().ToString()); })]
		+ SVerticalBox::Slot().AutoHeight()[MakeButton(LOCTEXT("GenerateCheckout", "Generate Checkout"), [this, S]
		{
			if (!S.IsValid()) return;
			TWeakPtr<SEditableTextBox> Field = BrowserUrl;
			S->GenerateCheckout([S, Field](const FString& Url)
			{
				if (TSharedPtr<SEditableTextBox> F = Field.Pin()) F->SetText(FText::FromString(Url));
				if (S.IsValid()) S->OpenBrowser(Url);
			});
		})]
		+ SVerticalBox::Slot().AutoHeight()[MakeButton(LOCTEXT("OpenWebshop", "Open Webshop"), [this, S]
		{
			if (!S.IsValid()) return;
			TWeakPtr<SEditableTextBox> Field = BrowserUrl;
			S->GenerateWebshop([S, Field](const FString& Url)
			{
				if (TSharedPtr<SEditableTextBox> F = Field.Pin()) F->SetText(FText::FromString(Url));
				if (S.IsValid()) S->OpenBrowser(Url);
			});
		})]);

	TSharedRef<SWidget> LinkBlock = Block(LOCTEXT("LinkWebshop", "LINK WEBSHOP"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, St::S(5)))
		[
			MakeButton(LOCTEXT("ScanQr", "Scan QR Code"), [S] { if (S.IsValid()) S->OpenScanner(); }, &Style->Primary)
		]);

	return Scroll(Columns(
		SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[CardBlock] + SVerticalBox::Slot().AutoHeight()[LinkBlock],
		SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[BrowserBlock]));
}

TSharedRef<SWidget> SStashSampleApp::SettingsScreen()
{
	const FString Version = Sample.IsValid() ? Sample->SdkVersion() : FString();
	TWeakObjectPtr<UStashSampleSubsystem> S = Sample;
	return Scroll(Columns(
		Block(LOCTEXT("PresentationOptions", "PRESENTATION OPTIONS"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[NavRow(LOCTEXT("CardOptionsNav", "Card options"), EScreen::CardOptions)]
			+ SVerticalBox::Slot().AutoHeight()[Divider()]
			+ SVerticalBox::Slot().AutoHeight()[NavRow(LOCTEXT("BrowserOptionsNav", "Browser options"), EScreen::BrowserOptions)]
			+ SVerticalBox::Slot().AutoHeight()[Divider()]
			+ SVerticalBox::Slot().AutoHeight()[NavRow(LOCTEXT("ScannerOptionsNav", "QR Code scan options"), EScreen::ScannerOptions)]),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Block(LOCTEXT("Other", "OTHER"),
			ToggleRow(LOCTEXT("LockLandscape", "Lock app to landscape"),
				[S] { return S.IsValid() && S->IsLandscapeLocked(); }, [S](bool On) { if (S.IsValid()) S->SetLockLandscape(On); }))]
		+ SVerticalBox::Slot().AutoHeight()[Block(LOCTEXT("About", "ABOUT"),
			InfoRow(LOCTEXT("SdkVersion", "SDK version"), FText::FromString(Version)))]));
}

TSharedRef<SWidget> SStashSampleApp::CardOptionsScreen()
{
	TWeakObjectPtr<UStashSampleSubsystem> S = Sample;
	auto Config = [S]() -> FStashCardConfig& { static FStashCardConfig Fallback; return S.IsValid() ? S->CardConfig : Fallback; };

	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Block(LOCTEXT("General", "GENERAL"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ToggleRow(LOCTEXT("PreferPortrait", "Prefer portrait"),
				[Config] { return Config().OrientationPreference == EStashOrientationPreference::Portrait; },
				[Config](bool On) { Config().OrientationPreference = On ? EStashOrientationPreference::Portrait : EStashOrientationPreference::FollowHost; })]
			+ SVerticalBox::Slot().AutoHeight()[Divider()]
			+ SVerticalBox::Slot().AutoHeight()[ToggleRow(LOCTEXT("AllowDismiss", "Allow dismissal"),
				[Config] { return Config().bAllowDismiss; }, [Config](bool On) { Config().bAllowDismiss = On; })]
			+ SVerticalBox::Slot().AutoHeight()[Divider()]
			+ SVerticalBox::Slot().AutoHeight()[ToggleRow(LOCTEXT("AutoClose", "Auto-close on payment event"),
				[Config] { return Config().bAutoClose; }, [Config](bool On) { Config().bAutoClose = On; })])];
	if (IsAndroid() || !IsMobile())
	{
		Left->AddSlot().AutoHeight()[Block(LOCTEXT("Backdrop", "BACKDROP"),
			ToggleRow(LOCTEXT("PortraitBackdrop", "Portrait backdrop"),
				[S] { return S.IsValid() && S->bCaptureBackdrop; }, [S](bool On) { if (S.IsValid()) S->bCaptureBackdrop = On; }))];
	}

	TSharedRef<SWidget> Right = Block(LOCTEXT("ResponsiveSize", "RESPONSIVE SIZE"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SliderRow(LOCTEXT("Width", "Preferred content width"), 240, 800,
			[Config] { return Config().PreferredContentWidth; }, [Config](float V) { Config().PreferredContentWidth = V; })]
		+ SVerticalBox::Slot().AutoHeight()[SliderRow(LOCTEXT("Height", "Preferred content height"), 240, 1200,
			[Config] { return Config().PreferredContentHeight; }, [Config](float V) { Config().PreferredContentHeight = V; })]
		+ SVerticalBox::Slot().AutoHeight()[SliderRow(LOCTEXT("MaxHeight", "Maximum content height (0 = unlimited)"), 0, 1400,
			[Config] { return Config().MaximumContentHeight; }, [Config](float V) { Config().MaximumContentHeight = V; })]
		+ SVerticalBox::Slot().AutoHeight()[SliderRow(LOCTEXT("Margin", "Edge margin"), 0, 64,
			[Config] { return Config().EdgeMargin; }, [Config](float V) { Config().EdgeMargin = V; })]);

	return Scroll(Columns(Left, Right));
}

TSharedRef<SWidget> SStashSampleApp::BrowserOptionsScreen()
{
	TWeakObjectPtr<UStashSampleSubsystem> S = Sample;
	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	if (IsAndroid() || !IsMobile())
	{
		Rows->AddSlot().AutoHeight()[ToggleRow(LOCTEXT("KeepAlive", "Keep-alive service (Android)"),
			[S] { return S.IsValid() && S->bKeepAlive; }, [S](bool On) { if (S.IsValid()) S->bKeepAlive = On; })];
	}
	if (IsIOS() || !IsMobile())
	{
		Rows->AddSlot().AutoHeight()[ToggleRow(LOCTEXT("BrowserPortrait", "Prefer portrait (iOS)"),
			[S] { return S.IsValid() && S->BrowserConfig.OrientationPreference == EStashOrientationPreference::Portrait; },
			[S](bool On) { if (S.IsValid()) S->BrowserConfig.OrientationPreference = On ? EStashOrientationPreference::Portrait : EStashOrientationPreference::FollowHost; })];
	}
	return Scroll(Columns(Block(LOCTEXT("General", "GENERAL"), Rows), SNew(SSpacer)));
}

TSharedRef<SWidget> SStashSampleApp::ScannerOptionsScreen()
{
	return SAssignNew(ScannerHost, SBox)[ScannerForm()];
}

TSharedRef<SWidget> SStashSampleApp::ScannerForm()
{
	TWeakObjectPtr<UStashSampleSubsystem> S = Sample;
	auto Config = [S]() -> FStashScannerConfig& { static FStashScannerConfig Fallback; return S.IsValid() ? S->ScannerConfig : Fallback; };
	auto Field = [this, Config](const FText& Text, FString FStashScannerConfig::* Member)
	{
		return FieldRow(Text, [Config, Member] { return Config().*Member; }, [Config, Member](const FString& V) { Config().*Member = V; });
	};
	TSharedRef<SWidget> Left = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Block(LOCTEXT("Header", "HEADER"), Field(LOCTEXT("HeaderText", "Header text"), &FStashScannerConfig::HeaderText))]
		+ SVerticalBox::Slot().AutoHeight()[Block(LOCTEXT("InfoCallout", "INFO CALLOUT"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ToggleRow(LOCTEXT("ShowCallout", "Show info callout"),
				[Config] { return Config().bShowCallout; }, [Config](bool On) { Config().bShowCallout = On; })]
			+ SVerticalBox::Slot().AutoHeight()[Field(LOCTEXT("CalloutTitle", "Callout title"), &FStashScannerConfig::CalloutTitle)]
			+ SVerticalBox::Slot().AutoHeight()[Field(LOCTEXT("CalloutSubtitle", "Callout subtitle"), &FStashScannerConfig::CalloutSubtitle)])];
	TSharedRef<SWidget> Right = Block(LOCTEXT("StatusText", "STATUS TEXT"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Field(LOCTEXT("CameraUnavailable", "Camera unavailable text"), &FStashScannerConfig::CameraUnavailableText)]
		+ SVerticalBox::Slot().AutoHeight()[Field(LOCTEXT("Connected", "Connected text"), &FStashScannerConfig::ConnectedText)]
		+ SVerticalBox::Slot().AutoHeight()[Field(LOCTEXT("InvalidCode", "Invalid code text"), &FStashScannerConfig::InvalidCodeText)]);
	return Scroll(Columns(Left, Right));
}

// ============================================================================
// Instances
// ============================================================================

TSharedRef<SWidget> SStashSampleApp::InstancesScreen()
{
	return Scroll(Columns(
		Block(LOCTEXT("InstancesTitle", "INSTANCES"), SAssignNew(InstanceList, SVerticalBox)),
		Block(LOCTEXT("AboutInstances", "ABOUT INSTANCES"),
			SNew(STextBlock).Font(St::Font(13)).ColorAndOpacity(St::Muted()).AutoWrapText(true).Margin(FMargin(0, St::S(10)))
			.Text(LOCTEXT("InstancesHelp", "An instance is an App ID and ingress secret from Stash Studio. The sample signs its checkout and webshop links, and the shop's purchases, with the selected one. Howling Woods is the shared test instance of the Stash samples. Instances you add stay on this device; production games create links on their backend instead. Paste imports instances exported from the native sample.")))));
}

void SStashSampleApp::RefreshInstances()
{
	UStashSampleSubsystem* S = Sample.Get();
	if (!InstanceList.IsValid() || !S)
	{
		return;
	}
	InstanceList->ClearChildren();
	const TArray<FStashSampleInstance>& Instances = S->State()->Instances;
	if (Instances.Num() == 0)
	{
		InstanceList->AddSlot().AutoHeight().Padding(FMargin(0, St::S(12)))
		[
			SNew(STextBlock).Font(St::Font(14)).ColorAndOpacity(St::Muted()).AutoWrapText(true)
			.Text(LOCTEXT("NoInstances", "No instances yet. Add one with your App ID and ingress secret to generate real links."))
		];
		return;
	}
	for (int32 I = 0; I < Instances.Num(); ++I)
	{
		const FStashSampleInstance& Instance = Instances[I];
		const FString Id = Instance.Id;
		const bool bSelected = Id == S->State()->SelectedInstanceId;
		if (I > 0)
		{
			InstanceList->AddSlot().AutoHeight()[Divider()];
		}
		InstanceList->AddSlot().AutoHeight()
		[
			SNew(SBox).MinDesiredHeight(St::S(50))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SButton).ButtonStyle(&Style->Plain).VAlign(VAlign_Center)
					.OnClicked_Lambda([this, Id] { if (Sample.IsValid()) Sample->SelectInstance(Id); RefreshInstances(); return FReply::Handled(); })
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0, 0, St::S(12), 0))
						[
							SNew(SBox).WidthOverride(St::S(20)).HeightOverride(St::S(20))
							[
								SNew(SImage).Image(bSelected ? &Style->RadioOnBrush : &Style->RadioOffBrush)
							]
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							// Ends in an ellipsis instead of clipping when the column is narrow (two columns on tablets).
							SNew(STextBlock).Text(FText::FromString(Instance.Name.IsEmpty() ? TEXT("(unnamed)") : Instance.Name))
							.Font(St::Font(15)).ColorAndOpacity(St::Text()).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(St::S(8), 0))
						[
							SNew(SBorder).BorderImage(Instance.bProduction ? &Style->TagProdBrush : &Style->TagTestBrush)
							.Padding(FMargin(St::S(8), St::S(2)))
							[
								Label(FText::FromString(Instance.bProduction ? TEXT("PROD") : TEXT("TEST")), 11,
									Instance.bProduction ? St::Danger() : St::Accent(), true)
							]
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).HeightOverride(St::S(34))
					[
						SNew(SButton).ButtonStyle(&Style->Action).VAlign(VAlign_Center).ContentPadding(FMargin(St::S(14), 0))
						.OnClicked_Lambda([this, Id] { EditingId = Id; Show(EScreen::InstanceEdit); return FReply::Handled(); })
						[
							Label(LOCTEXT("Edit", "Edit"), 14, St::Accent(), true)
						]
					]
				]
			]
		];
	}
}

TSharedRef<SWidget> SStashSampleApp::InstanceEditScreen()
{
	return SAssignNew(InstanceHost, SBox);
}

TSharedRef<SWidget> SStashSampleApp::InstanceForm()
{
	TWeakObjectPtr<UStashSampleSubsystem> S = Sample;
	const FString Id = EditingId;
	// Each edit finds the instance again (the array may have changed) and saves right away.
	auto Find = [S, Id]() -> FStashSampleInstance*
	{
		return S.IsValid() ? S->State()->Instances.FindByPredicate([&Id](const FStashSampleInstance& I) { return I.Id == Id; }) : nullptr;
	};
	auto Field = [this, Find, S](const FText& Text, FString FStashSampleInstance::* Member, bool bPassword = false)
	{
		return FieldRow(Text,
			[Find, Member] { FStashSampleInstance* I = Find(); return I ? I->*Member : FString(); },
			[Find, Member, S](const FString& V) { if (FStashSampleInstance* I = Find()) { I->*Member = V.TrimStartAndEnd(); S->SaveState(); } },
			bPassword);
	};
	return Scroll(Columns(
		Block(LOCTEXT("Instance", "INSTANCE"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Field(LOCTEXT("Name", "Name"), &FStashSampleInstance::Name)]
			+ SVerticalBox::Slot().AutoHeight()[Field(LOCTEXT("AppId", "App ID"), &FStashSampleInstance::AppId)]
			+ SVerticalBox::Slot().AutoHeight()[Field(LOCTEXT("Secret", "Ingress secret"), &FStashSampleInstance::Secret, true)]),
		Block(LOCTEXT("Player", "PLAYER AND ENVIRONMENT"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Field(LOCTEXT("UserId", "User ID"), &FStashSampleInstance::UserId)]
			+ SVerticalBox::Slot().AutoHeight()[ToggleRow(LOCTEXT("Production", "Production"),
				[Find] { FStashSampleInstance* I = Find(); return I && I->bProduction; },
				[Find, S](bool On) { if (FStashSampleInstance* I = Find()) { I->bProduction = On; S->SaveState(); } })])));
}

// ============================================================================
// Shop (stash-pay-demoapp's game store)
// ============================================================================

TSharedRef<SWidget> SStashSampleApp::ShopCounter(FName Icon, TFunction<int32()> Count) const
{
	return SNew(SBox).HeightOverride(St::S(40))
		[
			SNew(SBorder).BorderImage(&Style->ShopChip).Padding(FMargin(St::S(10), 0)).VAlign(VAlign_Center)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(St::S(22)).HeightOverride(St::S(22))[SNew(SImage).Image(Style->Image(Icon))]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(St::S(6), 0, 0, 0))
				[
					SNew(STextBlock).Font(St::Font(15, true)).ColorAndOpacity(FLinearColor::White)
					.Text_Lambda([Count] { return FText::AsNumber(Count()); })
				]
			]
		];
}

TSharedRef<SWidget> SStashSampleApp::ShopCard(int32 Index)
{
	const FStashShopProduct& Product = UStashSampleSubsystem::Products()[Index];
	const FText Price = FText::FromString(TEXT("$") + Product.Price);
	return SNew(SBox).WidthOverride(St::S(CardWidth)).HeightOverride(St::S(CardHeight))
		[
			SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(Style->Image(Product.Card))]
			+ SOverlay::Slot().Padding(FMargin(St::S(12), 0, St::S(12), St::S(12)))
			[
				SNew(SVerticalBox)
				// Title in the card's colored band (the top 22% of the art); long names take two lines.
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).HeightOverride(St::S(CardHeight) * 0.215f).VAlign(VAlign_Center).HAlign(HAlign_Fill)
					[
						GameLabel(FText::FromString(Product.Name), 15)
					]
				]
				// Square item slot with the icon inset to about 70%, never stretched.
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0, St::S(4), 0, 0))
				[
					SNew(SBox).WidthOverride(St::S(84)).HeightOverride(St::S(84))
					[
						SNew(SOverlay)
						+ SOverlay::Slot()[SNew(SImage).Image(Style->Image(Product.Slot))]
						+ SOverlay::Slot().Padding(St::S(84) * 0.15f)
						[
							SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image(Style->Image(Product.Icon))]
						]
					]
				]
				// The checkout variant the link asks for (demo store subhead).
				+ SVerticalBox::Slot().FillHeight(1.f).VAlign(VAlign_Center).HAlign(HAlign_Center).Padding(FMargin(St::S(2), St::S(4)))
				[
					SNew(STextBlock).Font(St::Font(13, true)).ColorAndOpacity(St::Rgb(0x6E, 0x52, 0x30))
					.Text(FText::FromString(Product.Platform == TEXT("IOS") ? TEXT("Stripe-like UI") : TEXT("Galleon-like UI")))
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).HeightOverride(St::S(42))
					[
						SNew(SButton).ButtonStyle(&Style->YellowButton).HAlign(HAlign_Center).VAlign(VAlign_Center)
						.IsEnabled_Lambda([this, Index] { return !Sample.IsValid() || !Sample->IsBuying() || Sample->BuyingIndex() == Index; })
						.OnClicked_Lambda([this, Index] { if (Sample.IsValid()) Sample->Buy(Index); return FReply::Handled(); })
						[
							SNew(STextBlock).Font(St::Font(18, true)).ColorAndOpacity(St::Rgb(0x7A, 0x4B, 0x00))
							.ShadowOffset(FVector2D(0, St::S(1))).ShadowColorAndOpacity(FLinearColor(1, 1, 1, 0.4f))
							.Text_Lambda([this, Index, Price] { return Sample.IsValid() && Sample->BuyingIndex() == Index ? FText::FromString(TEXT("...")) : Price; })
						]
					]
				]
			]
		];
}

TSharedRef<SWidget> SStashSampleApp::ShopResultDialog()
{
	return SNew(SBox).WidthOverride(St::S(360)).HeightOverride(St::S(390))
		[
			SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(Style->Image("modal_base"))]
			+ SOverlay::Slot()
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).HeightOverride(St::S(390) * 0.155f).HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(St::Font(18, true)).ColorAndOpacity(FLinearColor::White)
						.ShadowOffset(FVector2D(0, St::S(1.5f))).ShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.55f))
						.Text_Lambda([this] { return FText::FromString(ResultTitle); })
					]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0, St::S(14), 0, 0))
				[
					SNew(SBox).WidthOverride(St::S(110)).HeightOverride(St::S(110))
					[
						SNew(SOverlay)
						+ SOverlay::Slot()
						[
							SNew(SImage).Image_Lambda([this] { return bResultSuccess ? &Style->RewardCircle : &Style->FailCircle; })
						]
						+ SOverlay::Slot().Padding(St::S(22))
						[
							SNew(SImage).Image_Lambda([this] { return Style->Image(ResultIcon); })
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(St::S(24), St::S(10), St::S(24), 0))
				[
					SNew(STextBlock).Font(St::Font(13, true)).ColorAndOpacity(St::Rgb(0x6B, 0x55, 0x38)).AutoWrapText(true)
					.Justification(ETextJustify::Center)
					.Text_Lambda([this] { return FText::FromString(ResultMessage); })
				]
				+ SVerticalBox::Slot().FillHeight(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SAssignNew(ResultGrantBox, SVerticalBox)
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0, 0, 0, St::S(20)))
				[
					SNew(SBox).WidthOverride(St::S(180)).HeightOverride(St::S(52))
					[
						SNew(SButton).ButtonStyle(&Style->YellowButton).HAlign(HAlign_Center).VAlign(VAlign_Center)
						.OnClicked_Lambda([this] { bShopResult = false; return FReply::Handled(); })
						[
							SNew(STextBlock).Font(St::Font(16, true)).ColorAndOpacity(St::Rgb(0x7A, 0x4B, 0x00))
							.Text_Lambda([this] { return bResultSuccess ? LOCTEXT("Awesome", "Awesome!") : LOCTEXT("Ok", "OK"); })
						]
					]
				]
			]
		];
}

void SStashSampleApp::ShowPurchaseResult(bool bSuccess, const FStashShopProduct* Product, const TArray<FStashShopGrant>& Granted, const FString& Message)
{
	bResultSuccess = bSuccess;
	ResultTitle = bSuccess ? TEXT("Purchase Complete") : TEXT("Purchase Failed");
	ResultIcon = bSuccess ? (Product ? Product->Icon : FName("tickV1_icon_128px")) : FName("close_icon_128px");
	ResultMessage = bSuccess ? (Granted.Num() > 0 ? TEXT("Added to your inventory") : TEXT("Items added to your inventory")) : Message;
	ResultGrants = Granted;
	if (ResultGrantBox.IsValid())
	{
		ResultGrantBox->ClearChildren();
		for (const FStashShopGrant& Grant : ResultGrants)
		{
			ResultGrantBox->AddSlot().AutoHeight().Padding(FMargin(0, St::S(3)))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0, 0, St::S(8), 0))
				[
					SNew(SBox).WidthOverride(St::S(26)).HeightOverride(St::S(26))[SNew(SImage).Image(Style->Image(Grant.Icon))]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					Label(FText::FromString(Grant.Label), 16, St::Rgb(0x2A, 0x1B, 0x4A), true)
				]
			];
		}
	}
	bShopResult = true;
}

TSharedRef<SWidget> SStashSampleApp::ShopBackground()
{
	// Sky, clouds and outlined hills, placed in fractions of the screen so they fit either orientation. In portrait
	// the hills reach further past the sides, so they stay wide, round hills on a narrow screen.
	auto Width = [this] { return float(ScreenUnits.X) * (bLandscape ? 1.f : 2.f); };
	auto Height = [this] { return float(ScreenUnits.Y); };
	auto Shift = [this] { return bLandscape ? 0.f : -float(ScreenUnits.X) * 0.5f; };
	return SNew(SOverlay)
		.Visibility_Lambda([this] { return Current == EScreen::Shop ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		+ SOverlay::Slot()[SNew(SImage).Image(&Style->SkyBrush)]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)
		.Padding(TAttribute<FMargin>::CreateLambda([this, Height] { return FMargin(St::S(0.09f * float(ScreenUnits.X)), St::S(0.18f * Height()), 0, 0); }))
		[
			SNew(SBox).WidthOverride(St::S(120)).HeightOverride(St::S(34))[SNew(SImage).Image(&Style->Cloud)]
		]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top)
		.Padding(TAttribute<FMargin>::CreateLambda([this, Height] { return FMargin(0, St::S((bLandscape ? 0.26f : 0.52f) * Height()), St::S(0.07f * float(ScreenUnits.X)), 0); }))
		[
			SNew(SBox).WidthOverride(St::S(150)).HeightOverride(St::S(40))[SNew(SImage).Image(&Style->Cloud)]
		]
		+ SOverlay::Slot().VAlign(VAlign_Bottom)
		.Padding(TAttribute<FMargin>::CreateLambda([Width, Shift] { return FMargin(St::S(Shift() - 0.15f * Width()), 0, St::S(0.25f * Width() + Shift()), -St::S(330)); }))
		[
			SNew(SBox).HeightOverride(St::S(470))[SNew(SImage).Image(&Style->HillFar)]
		]
		+ SOverlay::Slot().VAlign(VAlign_Bottom)
		.Padding(TAttribute<FMargin>::CreateLambda([Width, Shift] { return FMargin(St::S(0.29f * Width() + Shift()), 0, St::S(Shift() - 0.21f * Width()), -St::S(350)); }))
		[
			SNew(SBox).HeightOverride(St::S(480))[SNew(SImage).Image(&Style->HillMid)]
		]
		+ SOverlay::Slot().VAlign(VAlign_Bottom)
		.Padding(TAttribute<FMargin>::CreateLambda([Width, Shift] { return FMargin(St::S(Shift() - 0.115f * Width()), 0, St::S(Shift() - 0.115f * Width()), -St::S(400)); }))
		[
			SNew(SBox).HeightOverride(St::S(470))[SNew(SImage).Image(&Style->HillNear)]
		];
}

TSharedRef<SWidget> SStashSampleApp::ShopScreen()
{
	TWeakObjectPtr<UStashSampleSubsystem> S = Sample;
	TSharedRef<SStashSampleGrid> Cards = SNew(SStashSampleGrid)
		.Columns_Lambda([this] { return bLandscape ? 4 : 2; })
		.Stretch(false).ColumnGap(St::S(CardGap)).RowGap(St::S(CardGap));
	for (int32 I = 0; I < UStashSampleSubsystem::Products().Num(); ++I)
	{
		Cards->AddCell(ShopCard(I));
	}
	const FString Version = S.IsValid() ? S->SdkVersion() : FString();

	// The shop scale (UpdateLayout) sizes the cards, the top bar and the text together.
	return SNew(SDPIScaler).DPIScale_Lambda([this] { return ShopScale; })
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SVerticalBox)
				// Top bar: brand and inventory (the status bar area above it is filled in its colour).
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder).BorderImage(&Style->ShopBar).Padding(FMargin(St::S(16), St::S(8), St::S(16), St::S(10)))
					[
						SNew(SHorizontalBox)
						// The Stash wordmark (2000 x 506).
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(St::S(8), 0, 0, 0))
						[
							SNew(SBox).WidthOverride(St::S(30) * 2000.f / 506.f).HeightOverride(St::S(30))[SNew(SImage).Image(Style->Image("stash_wordmark"))]
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SBox).HeightOverride(St::S(40))
						]
						// Inventory, once there is some (as in the demo store).
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(St::S(8), 0, 0, 0))
						[
							SNew(SBox).Visibility_Lambda([S] { return S.IsValid() && S->State()->Gems > 0 ? EVisibility::Visible : EVisibility::Collapsed; })
							[
								ShopCounter("gem_icon_128px", [S] { return S.IsValid() ? S->State()->Gems : 0; })
							]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(St::S(8), 0, 0, 0))
						[
							SNew(SBox).Visibility_Lambda([S] { return S.IsValid() && S->State()->Boosters > 0 ? EVisibility::Visible : EVisibility::Collapsed; })
							[
								ShopCounter("coin_icon_128px", [S] { return S.IsValid() ? S->State()->Boosters : 0; })
							]
						]
					]
				]
				+ SVerticalBox::Slot().FillHeight(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					Cards
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0, 0, 0, St::S(8)))
				[
					SNew(SBorder).BorderImage(&Style->ShopPill).Padding(FMargin(St::S(12), St::S(5)))
					[
						SNew(STextBlock).Font(St::Font(11, true)).ColorAndOpacity(St::Rgb(0xED, 0xE3, 0xFF))
						.Text(FText::FromString(TEXT("Stash Native SDK ") + Version))
					]
				]
			]
			// The purchase result over the store, shrunk to fit small screens.
			+ SOverlay::Slot()
			[
				SNew(SBorder).BorderImage(&Style->DimBrush).Padding(St::S(16))
				.Visibility_Lambda([this] { return bShopResult ? EVisibility::Visible : EVisibility::Collapsed; })
				[
					SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
					[
						ShopResultDialog()
					]
				]
			]
		];
}

#undef LOCTEXT_NAMESPACE

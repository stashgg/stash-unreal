// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Sample app look (Stash Native 3.0.0)

#include "StashSampleStyle.h"

#include "Engine/Texture2D.h"
#include "Styling/CoreStyle.h"

#include "StashSampleSubsystem.h"

namespace
{
	FSlateRoundedBoxBrush Rounded(const FLinearColor& Color, float Radius)
	{
		return FSlateRoundedBoxBrush(Color, FStashSampleStyle::S(Radius));
	}

	FButtonStyle MakeButton(const FLinearColor& Normal, const FLinearColor& Hovered, const FLinearColor& Pressed, float Radius)
	{
		return FButtonStyle()
			.SetNormal(Rounded(Normal, Radius))
			.SetHovered(Rounded(Hovered, Radius))
			.SetPressed(Rounded(Pressed, Radius))
			.SetDisabled(Rounded(Normal.CopyWithNewOpacity(0.5f), Radius))
			.SetNormalPadding(FMargin(0))
			.SetPressedPadding(FMargin(0));
	}

	FButtonStyle MakeImageButton(const FSlateBrush* Image)
	{
		FSlateBrush Pressed = Image ? *Image : FSlateBrush();
		Pressed.TintColor = FLinearColor(0.85f, 0.85f, 0.85f);
		return FButtonStyle()
			.SetNormal(Image ? *Image : FSlateBrush())
			.SetHovered(Image ? *Image : FSlateBrush())
			.SetPressed(Pressed)
			.SetDisabled(Pressed)
			.SetNormalPadding(FMargin(0))
			.SetPressedPadding(FMargin(0, FStashSampleStyle::S(2), 0, 0));
	}
}

FSlateFontInfo FStashSampleStyle::Font(float Px, bool bBold)
{
	// Slate font sizes are points at 96 DPI: 1 pt draws 4/3 px.
	return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", FMath::RoundToInt(S(Px) * 0.75f));
}

FStashSampleStyle::FStashSampleStyle(const UStashSampleSubsystem& Sample)
	: SectionBrush(Rounded(Card(), 14))
	, FieldBrush(Rgb(23, 23, 26), S(10), Line(), S(1))
	, FieldFocusBrush(Rgb(23, 23, 26), S(10), Accent(), S(1.5f))
	, ChipBrush(Rounded(Accent(), 12))
	, KnobBrush(Rounded(Rgb(255, 255, 255), 12))
	, SwitchOnBrush(Rounded(Accent(), 14))
	, SwitchOffBrush(Rounded(Rgb(66, 66, 76), 14))
	, DividerBrush(Rounded(Rgb(55, 55, 64), 0))
	, RadioOnBrush(Rgb(23, 23, 26), S(10), Accent(), S(6))
	, RadioOffBrush(Rgb(23, 23, 26), S(10), Rgb(90, 90, 104), S(2))
	, TagTestBrush(Rounded(Rgb(50, 60, 90), 6))
	, TagProdBrush(Rounded(Rgb(90, 50, 50), 6))
	, BackgroundBrush(Background())
	, BarBrush(Bar())
	, DimBrush(FLinearColor(0, 0, 0, 0.55f))
	, HillFar(Rgb(0x6F, 0xB8, 0xB1), S(400), Rgb(0x1A, 0x1A, 0x1A), S(2.5f))
	, HillMid(Rgb(0x7A, 0xCB, 0x6A), S(400), Rgb(0x1A, 0x1A, 0x1A), S(2.5f))
	, HillNear(Rgb(0x55, 0xA8, 0x48), S(400), Rgb(0x1A, 0x1A, 0x1A), S(2.5f))
	, Cloud(Rgb(255, 255, 255), S(20), Rgb(0xE3, 0xEC, 0xF7), S(3))
	, ShopBar(Rgb(0x1F, 0x1B, 0x2E), FVector4(0, 0, S(28), S(28)))
	, ShopChip(Rgb(0x13, 0x10, 0x1F), S(12), Rgb(0, 0, 0), S(2))
	, ShopPill(Rgb(0x1F, 0x1B, 0x2E, 0xCC), S(20), Rgb(0, 0, 0), S(1.5f))
	, OptionOn(Rgb(0xFF, 0xE3, 0xA3), S(12), Rgb(0xB9, 0x7A, 0x12), S(2.5f))
	, OptionOff(Rgb(0xFF, 0xF6, 0xE0), S(12), Rgb(0x8C, 0x6A, 0x3A), S(2.5f))
	, RewardCircle(Rgb(0xFF, 0xEF, 0xC2), S(65), Rgb(0x6E, 0x4B, 0x1A), S(4))
	, FailCircle(Rgb(0xFF, 0xE0, 0xDC), S(65), Rgb(0xB8, 0x30, 0x2F), S(4))
{
	for (const FName Name : {FName("card_purple"), FName("card_yellow"), FName("card_green"), FName("card_red"),
		FName("itemSlot_purple"), FName("itemSlot_yellow"), FName("itemSlot_green"), FName("itemSlot_red"),
		FName("button_green"), FName("button_yellow"), FName("button_red"), FName("modal_base"),
		FName("gem_icon_128px"), FName("coin_icon_128px"), FName("chestRuby_icon_128px"), FName("adventure_icon_128px"),
		FName("store_icon_128px"), FName("armor_icon_128px"), FName("settings_icon_128px"), FName("tickV1_icon_128px"),
		FName("close_icon_128px"), FName("stash_logo"), FName("stash_wordmark"), FName("sky")})
	{
		FSlateBrush Brush;
		if (UTexture2D* Texture = Sample.Texture(Name))
		{
			Brush.SetResourceObject(Texture);
			Brush.ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
		}
		else
		{
			// Missing art draws nothing rather than the default white box.
			Brush.TintColor = FLinearColor::Transparent;
		}
		Brush.DrawAs = ESlateBrushDrawType::Image;
		Images.Add(Name, Brush);
	}
	SkyBrush = *Image("sky");

	Button = MakeButton(Rgb(66, 66, 76), Rgb(80, 80, 92), Rgb(56, 56, 66), 10);
	Primary = MakeButton(Accent(), Rgb(110, 158, 255), Rgb(74, 122, 230), 10);
	Destructive = MakeButton(Rgb(50, 36, 40), Rgb(62, 42, 48), Rgb(44, 30, 34), 10);
	Nav = MakeButton(FLinearColor::Transparent, Rgb(50, 50, 58), Rgb(44, 44, 52), 0);
	Flat = MakeButton(FLinearColor::Transparent, FLinearColor::Transparent, Rgb(255, 255, 255, 20), 8);
	Action = MakeButton(Rgb(48, 48, 56), Rgb(60, 60, 70), Rgb(40, 40, 48), 17);
	Toolbar = MakeButton(FLinearColor::Transparent, Rgb(48, 48, 56), Rgb(40, 40, 48), 20);

	Field = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
	Field.SetBackgroundImageNormal(FieldBrush)
		.SetBackgroundImageHovered(FieldBrush)
		.SetBackgroundImageFocused(FieldFocusBrush)
		.SetBackgroundImageReadOnly(FieldBrush)
		.SetPadding(FMargin(S(12), S(10)))
		.SetForegroundColor(Text())
		.SetFocusedForegroundColor(Text())
		.SetBackgroundColor(FLinearColor::White);

	Slider = FCoreStyle::Get().GetWidgetStyle<FSliderStyle>("Slider");
	Slider.SetNormalBarImage(Rounded(Rgb(66, 66, 76), 3))
		.SetHoveredBarImage(Rounded(Rgb(66, 66, 76), 3))
		.SetNormalThumbImage(FSlateRoundedBoxBrush(Accent(), S(10), FVector2f(S(20), S(20))))
		.SetHoveredThumbImage(FSlateRoundedBoxBrush(Rgb(110, 158, 255), S(10), FVector2f(S(20), S(20))))
		.SetBarThickness(S(5));

	GreenButton = MakeImageButton(Image("button_green"));
	YellowButton = MakeImageButton(Image("button_yellow"));
	Plain = MakeButton(FLinearColor::Transparent, FLinearColor::Transparent, FLinearColor::Transparent, 0);
}

const FSlateBrush* FStashSampleStyle::Image(FName Name) const
{
	return Images.Find(Name);
}

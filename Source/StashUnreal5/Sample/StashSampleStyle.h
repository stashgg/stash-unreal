// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Sample app look: the stash-unity test app's theme and the demo shop's art (Stash Native 3.0.0)

#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/SlateFontInfo.h"
#include "Styling/SlateTypes.h"

class UStashSampleSubsystem;
class UTexture2D;

/**
 * Brushes and widget styles shared by the sample screens. Sizes are in the units of the stash-unity sample
 * (UI Toolkit, 470 units for the short side of a landscape phone); S() converts them to Slate units, which
 * the engine scales to 1080 px on the short side.
 */
struct FStashSampleStyle
{
	static constexpr float Unit = 1080.f / 470.f;
	static float S(float V) { return V * Unit; }
	static FSlateFontInfo Font(float Px, bool bBold = false);
	static FLinearColor Rgb(uint8 R, uint8 G, uint8 B, uint8 A = 255) { return FLinearColor(FColor(R, G, B, A)); }

	// Test app palette (StashSample.uss).
	static FLinearColor Background() { return Rgb(23, 23, 26); }
	static FLinearColor Bar() { return Rgb(31, 31, 36); }
	static FLinearColor Line() { return Rgb(48, 48, 56); }
	static FLinearColor Card() { return Rgb(41, 41, 46); }
	static FLinearColor Text() { return Rgb(238, 238, 242); }
	static FLinearColor Muted() { return Rgb(158, 158, 173); }
	static FLinearColor Accent() { return Rgb(92, 143, 255); }
	static FLinearColor Danger() { return Rgb(255, 110, 110); }

	explicit FStashSampleStyle(const UStashSampleSubsystem& Sample);

	/** Brush that draws a texture loaded by the sample (shop art), stretched to its slot. */
	const FSlateBrush* Image(FName Name) const;

	FSlateRoundedBoxBrush SectionBrush;
	FSlateRoundedBoxBrush FieldBrush;
	FSlateRoundedBoxBrush FieldFocusBrush;
	FSlateRoundedBoxBrush ChipBrush;
	FSlateRoundedBoxBrush KnobBrush;
	FSlateRoundedBoxBrush SwitchOnBrush;
	FSlateRoundedBoxBrush SwitchOffBrush;
	FSlateRoundedBoxBrush DividerBrush;
	FSlateRoundedBoxBrush RadioOnBrush;
	FSlateRoundedBoxBrush RadioOffBrush;
	FSlateRoundedBoxBrush TagTestBrush;
	FSlateRoundedBoxBrush TagProdBrush;
	FSlateColorBrush BackgroundBrush;
	FSlateColorBrush BarBrush;
	FSlateColorBrush DimBrush;

	FButtonStyle Button;
	FButtonStyle Primary;
	FButtonStyle Destructive;
	FButtonStyle Nav;
	FButtonStyle Flat;
	FButtonStyle Action;
	FButtonStyle Toolbar;
	FEditableTextBoxStyle Field;
	FSliderStyle Slider;

	// Shop (stash-pay-demoapp).
	FSlateBrush SkyBrush;
	FSlateRoundedBoxBrush HillFar;
	FSlateRoundedBoxBrush HillMid;
	FSlateRoundedBoxBrush HillNear;
	FSlateRoundedBoxBrush Cloud;
	FSlateRoundedBoxBrush ShopBar;
	FSlateRoundedBoxBrush ShopChip;
	FSlateRoundedBoxBrush ShopPill;
	FSlateRoundedBoxBrush OptionOn;
	FSlateRoundedBoxBrush OptionOff;
	FSlateRoundedBoxBrush RewardCircle;
	FSlateRoundedBoxBrush FailCircle;
	FButtonStyle GreenButton;
	FButtonStyle YellowButton;
	FButtonStyle Plain;

private:
	TMap<FName, FSlateBrush> Images;
};

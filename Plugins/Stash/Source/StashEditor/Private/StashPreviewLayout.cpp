// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Editor preview card geometry (Stash Native 3.0.0)

#include "StashPreviewLayout.h"

namespace
{
	/** Native switches between the bottom card and the floating card at 600 points or dp. */
	constexpr float WideWindowSize = 600.f;
}

FStashPreviewCardGeometry StashPreviewComputeCardGeometry(
	const FStashCardConfig& Config,
	const FVector2D& DeviceSize,
	const FMargin& SafeArea,
	float HandleHeight,
	float KeyboardHeight,
	bool bExpanded,
	float DragContentHeight)
{
	FStashPreviewCardGeometry Geometry;
	const float DeviceW = FMath::Max(0.f, static_cast<float>(DeviceSize.X));
	const float DeviceH = FMath::Max(0.f, static_cast<float>(DeviceSize.Y));

	float RegionLeft = SafeArea.Left;
	float RegionRight = DeviceW - SafeArea.Right;
	const float RegionTop = SafeArea.Top;
	float RegionBottom = DeviceH - SafeArea.Bottom;

	const bool bNarrow = (RegionRight - RegionLeft) < WideWindowSize;
	// Compact height is measured on the window, not on the space above the keyboard (Android does the same).
	const bool bCompactHeight = DeviceH < WideWindowSize;
	Geometry.bBottomAttached = bNarrow || bCompactHeight;

	if (Geometry.bBottomAttached && bNarrow)
	{
		// A full-width bottom card runs under the side insets, like the iOS sheet attached to the bottom edge.
		RegionLeft = 0.f;
		RegionRight = DeviceW;
	}
	if (!Geometry.bBottomAttached && KeyboardHeight > 0.f)
	{
		// The floating card stays above the keyboard. The bottom card keeps its frame and pads its content instead.
		RegionBottom = FMath::Min(RegionBottom, DeviceH - KeyboardHeight);
	}

	const float RegionW = FMath::Max(0.f, RegionRight - RegionLeft);
	const float RegionH = FMath::Max(0.f, RegionBottom - RegionTop);
	const float Margin = FMath::Min(FMath::Max(0.f, Config.EdgeMargin), FMath::Min(RegionW, RegionH) / 4.f);

	const float OuterHeight = FMath::Max(1.f, RegionH - (Geometry.bBottomAttached ? Margin : 2.f * Margin) - HandleHeight);
	float ContentCap = OuterHeight;
	if (Config.MaximumContentHeight > 0.f)
	{
		ContentCap = FMath::Min(ContentCap, Config.MaximumContentHeight);
	}
	ContentCap = FMath::Max(1.f, ContentCap);
	Geometry.RestingContentHeight = FMath::Clamp(Config.PreferredContentHeight, 1.f, ContentCap);
	Geometry.ExpandedContentHeight = ContentCap;
	Geometry.ContentHeight = DragContentHeight > 0.f
		? FMath::Clamp(DragContentHeight, Geometry.RestingContentHeight, Geometry.ExpandedContentHeight)
		: (bExpanded ? Geometry.ExpandedContentHeight : Geometry.RestingContentHeight);

	const float Width = (Geometry.bBottomAttached && bNarrow)
		? RegionW
		: FMath::Clamp(Config.PreferredContentWidth, 1.f, FMath::Max(1.f, RegionW - 2.f * Margin));
	Geometry.BottomPaintThrough = Geometry.bBottomAttached ? SafeArea.Bottom : 0.f;

	const float SurfaceH = Geometry.SurfaceHeightFor(Geometry.ContentHeight, HandleHeight);
	const float X = RegionLeft + FMath::Max(0.f, (RegionW - Width) * 0.5f);
	const float Y = Geometry.bBottomAttached
		? DeviceH - SurfaceH
		: RegionTop + FMath::Max(0.f, (RegionH - SurfaceH) * 0.5f);
	Geometry.Position = FVector2D(X, Y);
	Geometry.Size = FVector2D(Width, SurfaceH);
	return Geometry;
}

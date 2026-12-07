// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Editor preview card geometry (Stash Native 3.1.0)

#pragma once

#include "CoreMinimal.h"
#include "Layout/Margin.h"
#include "StashTypes.h"

/**
 * Card frame in device coordinates (points or dp, top-left origin). The surface includes the drag-handle
 * strip above the web content and, for a bottom-attached card, the paint-through below it.
 */
struct FStashPreviewCardGeometry
{
	FVector2D Position = FVector2D::ZeroVector;
	FVector2D Size = FVector2D::ZeroVector;
	/** Web content height at rest (preferred height within the limits) and when expanded. */
	float RestingContentHeight = 0.f;
	float ExpandedContentHeight = 0.f;
	/** Web content height for the requested state. */
	float ContentHeight = 0.f;
	/** Surface below the web content: the home indicator or gesture bar zone of a bottom-attached card. */
	float BottomPaintThrough = 0.f;
	/** Attached to the bottom edge (phones); false for the centered floating card (tablets). */
	bool bBottomAttached = false;

	bool CanExpand() const { return ExpandedContentHeight > RestingContentHeight + 0.5f; }
	/** Surface height for a given web content height. */
	float SurfaceHeightFor(float InContentHeight, float HandleHeight) const { return InContentHeight + HandleHeight + BottomPaintThrough; }
};

/**
 * Resolves the card frame the way Stash Native 3.1.0 does (StashResolveGeometry on iOS,
 * StashCheckoutSizing on Android): windows narrower than 600 get a full-width card attached to the
 * bottom edge, windows shorter than 600 (landscape phones) a bottom card at the preferred width, and
 * larger windows a centered card. Content height is the preferred height, limited by
 * MaximumContentHeight and the safe area minus the edge margin.
 *
 * @param DeviceSize Screen size in the current orientation.
 * @param SafeArea Safe-area insets in the current orientation.
 * @param HandleHeight Height of the drag-handle strip above the web content.
 * @param KeyboardHeight Height of the visible soft keyboard, or 0. Shrinks the region of a centered card.
 * @param bExpanded Use the expanded content height.
 * @param DragContentHeight Content height while the player drags the handle, or 0.
 */
FStashPreviewCardGeometry StashPreviewComputeCardGeometry(
	const FStashCardConfig& Config,
	const FVector2D& DeviceSize,
	const FMargin& SafeArea,
	float HandleHeight,
	float KeyboardHeight,
	bool bExpanded,
	float DragContentHeight);

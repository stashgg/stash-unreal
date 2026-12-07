// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Sample app layout helper (Stash Native 3.1.0)

#pragma once

#include "CoreMinimal.h"
#include "Layout/ArrangedChildren.h"
#include "Widgets/SPanel.h"

/**
 * Lays its children out in rows of Columns cells; the column count is an attribute, so the same widgets
 * reflow when the screen rotates. Stretch cells share the allotted width (the two-column screens); fixed
 * cells keep their desired size (the shop cards).
 */
class SStashSampleGrid : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SStashSampleGrid)
		: _Columns(2), _Stretch(true), _ColumnGap(0.f), _RowGap(0.f) {}
		SLATE_ATTRIBUTE(int32, Columns)
		SLATE_ARGUMENT(bool, Stretch)
		SLATE_ARGUMENT(float, ColumnGap)
		SLATE_ARGUMENT(float, RowGap)
	SLATE_END_ARGS()

	SStashSampleGrid() : Children(this) {}

	void Construct(const FArguments& InArgs)
	{
		Columns = InArgs._Columns;
		bStretch = InArgs._Stretch;
		ColumnGap = InArgs._ColumnGap;
		RowGap = InArgs._RowGap;
	}

	void AddCell(const TSharedRef<SWidget>& Widget) { Children.Add(Widget); }

	virtual FChildren* GetChildren() override { return &Children; }

	virtual void OnArrangeChildren(const FGeometry& Geometry, FArrangedChildren& Arranged) const override
	{
		const int32 N = NumColumns();
		const float CellWidth = bStretch
			? FMath::Max(0.f, (float(Geometry.GetLocalSize().X) - ColumnGap * (N - 1)) / N)
			: MaxCellWidth();
		float Y = 0.f;
		for (int32 Row = 0; Row * N < Children.Num(); ++Row)
		{
			const float Height = RowHeight(Row);
			for (int32 Col = 0; Col < N && Row * N + Col < Children.Num(); ++Col)
			{
				const TSharedRef<SWidget> Child = ConstCastSharedRef<SWidget>(Children.GetChildAt(Row * N + Col));
				Arranged.AddWidget(Child->GetVisibility(), Geometry.MakeChild(Child,
					FVector2D(Col * (CellWidth + ColumnGap), Y), FVector2D(CellWidth, Height)));
			}
			Y += Height + RowGap;
		}
	}

	virtual FVector2D ComputeDesiredSize(float) const override
	{
		const int32 N = NumColumns();
		float Height = 0.f;
		const int32 Rows = FMath::DivideAndRoundUp(Children.Num(), N);
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			Height += RowHeight(Row) + (Row > 0 ? RowGap : 0.f);
		}
		const int32 Used = FMath::Min(N, Children.Num());
		return FVector2D(MaxCellWidth() * Used + ColumnGap * FMath::Max(0, Used - 1), Height);
	}

private:
	int32 NumColumns() const { return FMath::Max(1, Columns.Get()); }

	float MaxCellWidth() const
	{
		float Width = 0.f;
		for (int32 I = 0; I < Children.Num(); ++I)
		{
			Width = FMath::Max(Width, float(Children.GetChildAt(I)->GetDesiredSize().X));
		}
		return Width;
	}

	float RowHeight(int32 Row) const
	{
		const int32 N = NumColumns();
		float Height = 0.f;
		for (int32 I = Row * N; I < FMath::Min((Row + 1) * N, Children.Num()); ++I)
		{
			Height = FMath::Max(Height, float(Children.GetChildAt(I)->GetDesiredSize().Y));
		}
		return Height;
	}

	TSlotlessChildren<SWidget> Children;
	TAttribute<int32> Columns;
	bool bStretch = true;
	float ColumnGap = 0.f;
	float RowGap = 0.f;
};

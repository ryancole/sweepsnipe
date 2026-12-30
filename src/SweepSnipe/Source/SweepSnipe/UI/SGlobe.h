// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SLeafWidget.h"

class UMaterialInstanceDynamic;

/** The Earth, turning slowly, over all of the menu's background while it searches for an opponent. It fades in and out. */
class SGlobe : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGlobe) {}
		SLATE_ATTRIBUTE(bool, IsShown)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TAttribute<bool> IsShown;
	/** Loaded when it's first shown. */
	TStrongObjectPtr<UMaterialInstanceDynamic> Material;
	FSlateBrush Brush;
	/** From 0 to 1. */
	float Shown = 0.f;
	/** Radians. */
	float Turn = 0.f;
};

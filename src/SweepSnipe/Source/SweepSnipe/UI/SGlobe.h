// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SLeafWidget.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
struct FGlobeDot;

/** Where a place on the globe is on screen. Plain logic, so it can be unit tested. The shader does the same the other way around: scripts/editor/create_globe.py. */
struct SWEEPSNIPE_API FGlobePoint
{
	/** From the top left of the box the globe is in, in heights of the box. */
	FVector2f Position = FVector2f::ZeroVector;
	/** 1 in the middle of the globe, 0 at its edge, and less on the far side, where it can't be seen. */
	float Facing = 0.f;

	/** @param Latitude And Longitude in degrees. @param Turn In radians. @param Aspect The box's width by its height. */
	static FGlobePoint At(double Latitude, double Longitude, float Turn, float Scale, float Aspect);
};

/** The Earth, turning slowly, over all of the menu's background while it searches for an opponent, with a glowing dot wherever the game is played. It fades in and out. */
class SGlobe : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGlobe) {}
		SLATE_ATTRIBUTE(bool, IsShown)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** They fade in, whenever they come. */
	void SetDots(const TArray<FGlobeDot>& NewDots);

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TAttribute<bool> IsShown;
	/** Loaded when it's first shown. */
	TStrongObjectPtr<UMaterialInstanceDynamic> Material;
	FSlateBrush Brush;
	TStrongObjectPtr<UMaterialInterface> DotMaterial;
	FSlateBrush DotBrush;
	TArray<FGlobeDot> Dots;
	/** Like Shown. */
	float DotsShown = 0.f;
	/** Seconds, for the dots to pulse by. */
	float Time = 0.f;
	/** From 0 to 1. */
	float Shown = 0.f;
	/** Radians. */
	float Turn = 0.f;
};

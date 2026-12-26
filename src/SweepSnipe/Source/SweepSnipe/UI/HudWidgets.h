// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"

struct FHudState;
class SVerticalBox;

/** A part of the HUD drawn by hand. State belongs to SSweepSnipeHud and outlives its parts. */
class SHudPart : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SHudPart) {}
		SLATE_ARGUMENT(const FHudState*, State)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs) { State = InArgs._State; }

protected:
	const FHudState* State = nullptr;
};

/** The view's own marks: the scope overlay, the crosshair (red when on a target) and hit markers. Fills the screen. */
class SHudReticle : public SHudPart
{
public:
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void PaintScope(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer) const;
	void PaintCrosshair(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer) const;
	void PaintHitMarker(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer) const;
};

/** The shield: a bar bowed like the top of a visor. Solid blue when full, flashing red when nearly or fully gone. */
class SHudShieldBar : public SHudPart
{
public:
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(420.0, 34.0); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
};

/** The motion tracker: you in the middle, facing up, and a red dot for each opponent moving fast enough to show. */
class SHudMotionTracker : public SHudPart
{
public:
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(170.0, 170.0); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
};

/** How many grenades you carry, beside their icon: boxed in blue, or grey when there are none. */
class SHudGrenades : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHudGrenades) {}
		SLATE_ARGUMENT(const FHudState*, State)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};

/** The rifle, the ammo in reserve beside it and the rounds in the magazine below. Flashes red when nearly empty. Scoped, the scope shows the magazine instead. */
class SHudWeapon : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHudWeapon) {}
		SLATE_ARGUMENT(const FHudState*, State)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};

/** The match clock, the mode and a bar per player with their kills, leader on top and an arrow by yours. */
class SHudScoreboard : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHudScoreboard) {}
		SLATE_ARGUMENT(const FHudState*, State)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	TSharedRef<SWidget> MakeRow(const FHudState* State, int32 Row) const;
};

/** The score screen: everyone's kills, deaths, assists and KDA in a section per team, yours blue and others red, with your own row lit. */
class SHudScoreScreen : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHudScoreScreen) {}
		SLATE_ARGUMENT(const FHudState*, State)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** Adds rows as players join. Spare ones stay, collapsed. */
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	TSharedRef<SWidget> MakeRow(int32 Row) const;

	const FHudState* State = nullptr;
	TSharedPtr<SVerticalBox> Rows;
};

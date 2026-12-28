// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/HudWidgets.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Player/KeyBinds.h"
#include "Settings/SweepSnipeSettings.h"
#include "Styling/CoreStyle.h"
#include "UI/HudState.h"
#include "UI/HudStyle.h"
#include "UI/MenuStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

using namespace SweepSnipe;

namespace
{
	/** Hit markers stay up this long after the server confirms a hit. */
	constexpr double HitMarkerSeconds = 0.25;
	/** With this many rounds or fewer in the magazine the rifle flashes. */
	constexpr int32 LowMagazine = 1;

	void DrawBrush(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FSlateBrush* Brush, const FVector2f& Position, const FVector2f& Size, const FLinearColor& Color)
	{
		if (Size.X > 0.f && Size.Y > 0.f)
		{
			FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Position)), Brush, ESlateDrawEffect::None, Color);
		}
	}

	void DrawBox(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Position, const FVector2f& Size, const FLinearColor& Color)
	{
		DrawBrush(Out, Layer, Geometry, MenuStyle::White(), Position, Size, Color);
	}

	void DrawDisc(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Center, float Radius, const FLinearColor& Color)
	{
		DrawBrush(Out, Layer, Geometry, HudStyle::Brush("Disc"), Center - FVector2f(Radius), FVector2f(2.f * Radius), Color);
	}

	void DrawLines(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, TArray<FVector2f> Points, const FLinearColor& Color, float Thickness)
	{
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), MoveTemp(Points), ESlateDrawEffect::None, Color, true, Thickness);
	}

	void DrawRing(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Center, float Radius, const FLinearColor& Color, float Thickness)
	{
		constexpr int32 Segments = 48;
		TArray<FVector2f> Points;
		for (int32 Index = 0; Index <= Segments; ++Index)
		{
			const float Angle = UE_TWO_PI * Index / Segments;
			Points.Add(Center + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
		}
		DrawLines(Out, Layer, Geometry, MoveTemp(Points), Color, Thickness);
	}

	/** Fills between two lines with the same number of points. */
	void DrawBand(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, TConstArrayView<FVector2f> Top, TConstArrayView<FVector2f> Bottom, const FLinearColor& Color)
	{
		const FSlateRenderTransform& Transform = Geometry.GetAccumulatedRenderTransform();
		const FColor Packed = Color.ToFColor(true);
		TArray<FSlateVertex> Vertices;
		TArray<SlateIndex> Indices;
		for (int32 Index = 0; Index < Top.Num(); ++Index)
		{
			Vertices.Add(FSlateVertex::Make(Transform, Top[Index], FVector2f(0.5f), Packed));
			Vertices.Add(FSlateVertex::Make(Transform, Bottom[Index], FVector2f(0.5f), Packed));
			if (Index > 0)
			{
				const SlateIndex Last = SlateIndex(2 * Index);
				Indices.Append({ SlateIndex(Last - 2), Last, SlateIndex(Last - 1), Last, SlateIndex(Last + 1), SlateIndex(Last - 1) });
			}
		}
		const FSlateResourceHandle Texture = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*MenuStyle::White());
		FSlateDrawElement::MakeCustomVerts(Out, Layer, Texture, Vertices, Indices, nullptr, 0, 0);
	}

	TSharedRef<STextBlock> MakeText(int32 Size, TAttribute<FText> Text, TAttribute<FSlateColor> Color = FSlateColor(HudStyle::Text))
	{
		return SNew(STextBlock)
			.Text(MoveTemp(Text))
			.Font(MenuStyle::Font(Size))
			.ColorAndOpacity(MoveTemp(Color))
			.ShadowOffset(FVector2D(1.0, 1.0))
			.ShadowColorAndOpacity(HudStyle::Shadow);
	}

	/** An icon with a shadow like the text's. */
	TSharedRef<SWidget> MakeIcon(FName Brush, TAttribute<FSlateColor> Color)
	{
		return SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SImage).Image(HudStyle::Brush(Brush)).ColorAndOpacity(HudStyle::Shadow).RenderTransform(FSlateRenderTransform(FVector2f(1.5f, 1.5f)))
			]
			+ SOverlay::Slot()
			[
				SNew(SImage).Image(HudStyle::Brush(Brush)).ColorAndOpacity(MoveTemp(Color))
			];
	}
}

// ---- Reticle ----

int32 SHudReticle::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (State->bAlive)
	{
		if (State->bScoped)
		{
			PaintScope(AllottedGeometry, OutDrawElements, LayerId);
		}
		else
		{
			PaintCrosshair(AllottedGeometry, OutDrawElements, LayerId + 1);
		}
	}
	PaintHitMarker(AllottedGeometry, OutDrawElements, LayerId + 3);
	return LayerId + 3;
}

void SHudReticle::PaintScope(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer) const
{
	// A window of clear glass in the middle of a darkened view. Everything is measured from the aim, on a screen 1080 high.
	constexpr float HalfHeight = 224.f;
	constexpr float HalfWidthTop = 351.f;
	constexpr float HalfWidthBottom = 363.f;
	constexpr float CornerRadius = 20.f;
	const FVector2f Size(Geometry.GetLocalSize());
	const float Scale = Size.Y / 1080.f;
	if (Scale <= 0.f)
	{
		return;
	}
	const FGeometry Scope = Geometry.MakeChild(FVector2f(1.f, 1.f), FSlateLayoutTransform(Scale, Size * 0.5f));
	const FVector2f Screen = Size * 0.5f / Scale + FVector2f(1.f);
	const FVector2f Flip(-1.f, 1.f);

	// The window's right edge from top to bottom, its corners rounded. The left edge mirrors it.
	auto HalfWidthAt = [&](float Y) { return FMath::Lerp(HalfWidthTop, HalfWidthBottom, (Y + HalfHeight) / (2.f * HalfHeight)); };
	TArray<FVector2f> Right;
	constexpr int32 CornerSegments = 10;
	for (int32 Index = 0; Index <= CornerSegments; ++Index)
	{
		const float Angle = UE_HALF_PI * Index / CornerSegments;
		const float Y = -HalfHeight + CornerRadius * (1.f - FMath::Sin(Angle));
		Right.Insert(FVector2f(HalfWidthAt(Y) - CornerRadius * (1.f - FMath::Cos(Angle)), Y), 0);
	}
	for (int32 Index = 0; Index <= CornerSegments; ++Index)
	{
		const float Angle = UE_HALF_PI * Index / CornerSegments;
		const float Y = HalfHeight - CornerRadius * (1.f - FMath::Sin(Angle));
		Right.Add(FVector2f(HalfWidthAt(Y) - CornerRadius * (1.f - FMath::Cos(Angle)), Y));
	}

	DrawBox(Out, Layer, Scope, -Screen, FVector2f(2.f * Screen.X, Screen.Y - HalfHeight), HudStyle::ScopeSurround);
	DrawBox(Out, Layer, Scope, FVector2f(-Screen.X, HalfHeight), FVector2f(2.f * Screen.X, Screen.Y - HalfHeight), HudStyle::ScopeSurround);

	// Etched lines that bracket the middle of each side, with the glass outside them tinted.
	constexpr float BracketTop = 162.f;
	constexpr float BracketDepth = 20.f;
	constexpr float BracketSlope = 18.f;
	const TArray<FVector2f> Bracket = {
		FVector2f(HalfWidthAt(-BracketTop), -BracketTop),
		FVector2f(HalfWidthAt(-BracketTop + BracketSlope) - BracketDepth, -BracketTop + BracketSlope),
		FVector2f(HalfWidthAt(BracketTop - BracketSlope) - BracketDepth, BracketTop - BracketSlope),
		FVector2f(HalfWidthAt(BracketTop), BracketTop) };

	for (const FVector2f& Side : { FVector2f(1.f, 1.f), Flip })
	{
		TArray<FVector2f> Edge, ScreenEdge, Etched, GlassEdge;
		for (const FVector2f& Point : Right)
		{
			Edge.Add(Point * Side);
			ScreenEdge.Add(FVector2f(Screen.X, Point.Y) * Side);
		}
		for (const FVector2f& Point : Bracket)
		{
			Etched.Add(Point * Side);
			GlassEdge.Add(FVector2f(HalfWidthAt(Point.Y), Point.Y) * Side);
		}
		DrawBand(Out, Layer, Scope, Edge, ScreenEdge, HudStyle::ScopeSurround);
		DrawBand(Out, Layer, Scope, Etched, GlassEdge, HudStyle::ScopeGlass);
		DrawLines(Out, Layer + 1, Scope, MoveTemp(Etched), HudStyle::ScopeEtching, 2.f);

		// A graduated scale down each side: every fifth mark is longer, and they all grow from the outside in.
		constexpr int32 Marks = 25; // Either side of the middle one.
		constexpr float MarkSpacing = 6.f;
		constexpr float ScaleAt = 312.f;
		for (int32 Mark = -Marks; Mark <= Marks; ++Mark)
		{
			const float Length = Mark == 0 ? 22.f : Mark % 5 == 0 ? 16.f : 9.f;
			const float Y = Mark * MarkSpacing;
			const float Left = Side.X > 0.f ? ScaleAt - Length : -ScaleAt;
			const float Opacity = Mark % 5 == 0 ? 1.f : 0.7f;
			DrawBox(Out, Layer + 1, Scope, FVector2f(Left - 1.f, Y - 1.75f), FVector2f(Length + 2.f, 3.5f), HudStyle::ScopeEtching.CopyWithNewOpacity(0.55f * Opacity));
			DrawBox(Out, Layer + 2, Scope, FVector2f(Left, Y - 0.75f), FVector2f(Length, 1.5f), HudStyle::Text.CopyWithNewOpacity(Opacity));
		}

		// The horizontal hair: fine near the aim, heavy further out.
		DrawLines(Out, Layer + 1, Scope, { FVector2f(46.f, 0.f) * Side, FVector2f(172.f, 0.f) * Side }, HudStyle::ScopeEtching, 1.5f);
		DrawBox(Out, Layer + 1, Scope, FVector2f(Side.X > 0.f ? 172.f : -266.f, -5.f), FVector2f(94.f, 10.f), HudStyle::ScopeEtching);
	}

	// A light rim hides the steps in the window's edge.
	TArray<FVector2f> Rim = Right;
	for (int32 Index = Right.Num() - 1; Index >= 0; --Index)
	{
		Rim.Add(Right[Index] * Flip);
	}
	Rim.Add(FVector2f(Right[0]));
	DrawLines(Out, Layer + 1, Scope, MoveTemp(Rim), HudStyle::ScopeGlass.CopyWithNewOpacity(0.35f), 1.5f);

	// Holdover marks below the aim, narrower the further down they are.
	DrawLines(Out, Layer + 1, Scope, { FVector2f(0.f, 46.f), FVector2f(0.f, 196.f) }, HudStyle::ScopeEtching, 1.f);
	constexpr int32 Holdovers = 6;
	for (int32 Index = 0; Index < Holdovers; ++Index)
	{
		const float Y = 71.f + 25.f * Index;
		const float HalfLength = FMath::Lerp(34.f, 8.f, float(Index) / (Holdovers - 1));
		DrawLines(Out, Layer + 1, Scope, { FVector2f(-HalfLength, Y), FVector2f(HalfLength, Y) }, HudStyle::ScopeEtching, 1.5f);
	}

	// Hollow, so it never covers what it's on.
	constexpr float AimRadius = 9.f;
	DrawRing(Out, Layer + 1, Scope, FVector2f::ZeroVector, AimRadius, HudStyle::Shadow, 4.5f);
	DrawRing(Out, Layer + 2, Scope, FVector2f::ZeroVector, AimRadius, State->bOnTarget ? HudStyle::Foe : HudStyle::Text, 2.5f);

	// The magazine as a stack of cartridges lying on their sides. The top one goes first. Reloading leaves the scope.
	constexpr float RoundLength = 48.f;
	const float RoundWidth = State->bLauncherHeld ? 24.f : 14.f;
	const float RoundSpacing = State->bLauncherHeld ? 30.f : 19.f;
	constexpr float ReadoutLeft = -268.f;
	constexpr float StackBottom = 118.f;
	for (int32 Round = 0; Round < State->MagazineSize; ++Round)
	{
		const FLinearColor Color = Round < State->MagazineAmmo ? HudStyle::Text : HudStyle::Empty;
		// The icon stands upright, and turns about its middle.
		const FVector2f Middle(ReadoutLeft + 0.5f * RoundLength, StackBottom - RoundSpacing * Round);
		const FVector2f Upright(RoundWidth, RoundLength);
		for (const bool bShadow : { true, false })
		{
			const FVector2f At = Middle - Upright * 0.5f + (bShadow ? FVector2f(1.5f, 1.5f) : FVector2f::ZeroVector);
			FSlateDrawElement::MakeRotatedBox(Out, Layer + (bShadow ? 1 : 2), Scope.ToPaintGeometry(Upright, FSlateLayoutTransform(At)),
				HudStyle::Brush(State->bLauncherHeld ? "Rocket" : "Cartridge"), ESlateDrawEffect::None, UE_HALF_PI, TOptional<FVector2f>(), FSlateDrawElement::RelativeToElement,
				bShadow ? HudStyle::Shadow : Color);
		}
	}

	// Outlined, to be read against bright ground as well as shade.
	FSlateFontInfo ReadoutFont = FCoreStyle::GetDefaultFontStyle("Mono", 14);
	ReadoutFont.OutlineSettings = FFontOutlineSettings(2, HudStyle::ScopeEtching);
	auto Readout = [&](const FVector2f& At, const FString& Text)
	{
		FSlateDrawElement::MakeText(Out, Layer + 2, Scope.ToPaintGeometry(FVector2f(200.f, 24.f), FSlateLayoutTransform(At)), Text, ReadoutFont, ESlateDrawEffect::None, HudStyle::Text);
	};
	Readout(FVector2f(ReadoutLeft, 155.f), TEXT("DIST ") + FormatDistance(State->AimDistance));
	Readout(FVector2f(ReadoutLeft, 179.f), TEXT("ELEV ") + FormatElevation(State->AimPitch));
	Readout(FVector2f(242.f, 179.f), FString::Printf(TEXT("%.0fx"), State->Magnification));
}

void SHudReticle::PaintCrosshair(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer) const
{
	const FVector2f Middle = FVector2f(Geometry.GetLocalSize()) * 0.5f;
	if (State->bLauncherHeld)
	{
		// Broken into four arcs, and wide: a rocket goes exactly where the dot is, but needn't hit to hurt.
		constexpr float ArcRadius = 30.f;
		constexpr float HalfArcDegrees = 27.f;
		constexpr int32 Segments = 8;
		const FLinearColor ArcColor = State->bOnTarget ? HudStyle::Foe : HudStyle::Main;
		for (const float Center : { 0.f, 90.f, 180.f, 270.f })
		{
			TArray<FVector2f> Arc;
			for (int32 Index = 0; Index <= Segments; ++Index)
			{
				const float Angle = FMath::DegreesToRadians(Center + FMath::Lerp(-HalfArcDegrees, HalfArcDegrees, float(Index) / Segments));
				Arc.Add(Middle + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * ArcRadius);
			}
			DrawLines(Out, Layer, Geometry, Arc, HudStyle::Shadow.CopyWithNewOpacity(0.35f), 4.5f);
			DrawLines(Out, Layer, Geometry, MoveTemp(Arc), ArcColor, 2.5f);
		}
		DrawDisc(Out, Layer, Geometry, Middle, 2.f, ArcColor);
		return;
	}

	// The ring is the cone unscoped shots leave in, but never too small to see.
	constexpr float MinRadius = 14.f;
	const FVector2f Size(Geometry.GetLocalSize());
	const FVector2f& Center = Middle;
	const FLinearColor Color = State->bOnTarget ? HudStyle::Foe : HudStyle::Main;
	const float Radius = FMath::Max(MinRadius, SpreadRadius(State->SpreadDegrees, State->FieldOfView, Size.X));
	DrawRing(Out, Layer, Geometry, Center, Radius, HudStyle::Shadow.CopyWithNewOpacity(0.35f), 4.f);
	DrawRing(Out, Layer, Geometry, Center, Radius, Color, 2.f);
	DrawDisc(Out, Layer, Geometry, Center, 2.f, Color);
}

void SHudReticle::PaintHitMarker(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer) const
{
	const double SinceHit = State->Time - State->HitTime;
	if (SinceHit < 0.0 || SinceHit >= HitMarkerSeconds)
	{
		return;
	}
	const FVector2f Center = FVector2f(Geometry.GetLocalSize()) * 0.5f;
	const FLinearColor Color = State->bHitKilled ? FLinearColor(1.f, 0.15f, 0.1f) : FLinearColor::White;
	const float Inner = 18.f;
	const float Outer = State->bHitHeadshot ? 32.f : 26.f;
	for (const FVector2f& Corner : { FVector2f(1.f, 1.f), FVector2f(-1.f, 1.f), FVector2f(1.f, -1.f), FVector2f(-1.f, -1.f) })
	{
		const FVector2f Unit = Corner.GetSafeNormal();
		DrawLines(Out, Layer, Geometry, { Center + Unit * Inner, Center + Unit * Outer }, Color, 2.f);
	}
}

// ---- Shield ----

int32 SHudShieldBar::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	constexpr int32 Segments = 32;
	constexpr float Bow = 12.f; // How much lower the ends sit than the middle.
	constexpr float Slant = 12.f; // How much shorter the bottom edge is at each end.
	const FVector2f Size(AllottedGeometry.GetLocalSize());
	const float Height = Size.Y - Bow;

	auto EdgePoint = [&](float Alpha, bool bBottom)
	{
		const float Inset = bBottom ? Slant : 0.f;
		return FVector2f(FMath::Lerp(Inset, Size.X - Inset, Alpha), Bow * FMath::Square(2.f * Alpha - 1.f) + (bBottom ? Height : 0.f));
	};
	auto Edges = [&](float End, TArray<FVector2f>& Top, TArray<FVector2f>& Bottom)
	{
		for (int32 Index = 0; Index <= Segments; ++Index)
		{
			Top.Add(EdgePoint(End * Index / Segments, false));
			Bottom.Add(EdgePoint(End * Index / Segments, true));
		}
	};

	const bool bFlash = State->bShieldFlashing;
	TArray<FVector2f> Top, Bottom;
	Edges(1.f, Top, Bottom);
	DrawBand(OutDrawElements, LayerId, AllottedGeometry, Top, Bottom,
		bFlash ? HudStyle::Flash(State->Time, HudStyle::Foe.CopyWithNewOpacity(0.55f), HudStyle::Panel) : HudStyle::Panel);

	if (State->ShieldFraction > 0.f)
	{
		TArray<FVector2f> FillTop, FillBottom;
		Edges(State->ShieldFraction, FillTop, FillBottom);
		DrawBand(OutDrawElements, LayerId + 1, AllottedGeometry, FillTop, FillBottom, bFlash ? HudStyle::Foe : HudStyle::Shield);
	}

	TArray<FVector2f> Outline = Top;
	for (int32 Index = Bottom.Num() - 1; Index >= 0; --Index)
	{
		Outline.Add(Bottom[Index]);
	}
	Outline.Add(FVector2f(Top[0]));
	DrawLines(OutDrawElements, LayerId + 2, AllottedGeometry, MoveTemp(Outline), bFlash ? HudStyle::Flash(State->Time, HudStyle::Foe, HudStyle::Main) : HudStyle::Main, 1.5f);
	return LayerId + 2;
}

// ---- Motion tracker ----

int32 SHudMotionTracker::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	constexpr float DotRadius = 5.f;
	const FVector2f Center = FVector2f(AllottedGeometry.GetLocalSize()) * 0.5f;
	const float Radius = Center.X - 1.f;
	DrawDisc(OutDrawElements, LayerId, AllottedGeometry, Center, Radius, HudStyle::Panel);
	DrawDisc(OutDrawElements, LayerId + 1, AllottedGeometry, Center, Radius * 0.36f, HudStyle::Shield.CopyWithNewOpacity(0.25f));

	// A lighter wedge over what's in view.
	constexpr int32 Segments = 16;
	const float HalfAngle = FMath::DegreesToRadians(0.5f * State->FieldOfView);
	TArray<FVector2f> Rim, Middle;
	for (int32 Index = 0; Index <= Segments; ++Index)
	{
		const float Angle = FMath::Lerp(-HalfAngle, HalfAngle, float(Index) / Segments);
		Rim.Add(Center + FVector2f(FMath::Sin(Angle), -FMath::Cos(Angle)) * Radius);
		Middle.Add(Center);
	}
	DrawBand(OutDrawElements, LayerId + 1, AllottedGeometry, Rim, Middle, HudStyle::Main.CopyWithNewOpacity(0.14f));
	DrawRing(OutDrawElements, LayerId + 2, AllottedGeometry, Center, Radius, HudStyle::Main.CopyWithNewOpacity(0.6f), 1.5f);

	DrawDisc(OutDrawElements, LayerId + 3, AllottedGeometry, Center, DotRadius, HudStyle::Friend);
	for (const FHudState::FBlip& Blip : State->Blips)
	{
		DrawDisc(OutDrawElements, LayerId + 4, AllottedGeometry, Center + Blip.Position * (Radius - DotRadius), DotRadius, HudStyle::Foe.CopyWithNewOpacity(Blip.Opacity));
	}
	return LayerId + 4;
}

// ---- Grenades ----

void SHudGrenades::Construct(const FArguments& InArgs)
{
	const FHudState* State = InArgs._State;
	const TAttribute<FSlateColor> Color = TAttribute<FSlateColor>::CreateLambda([State]()
	{
		return FSlateColor(State->GrenadeCount > 0 ? HudStyle::Text : HudStyle::Empty);
	});
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SImage)
			.Image(HudStyle::Brush("SelectedBox"))
			.Visibility_Lambda([State]() { return State->GrenadeCount > 0 ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
		]
		+ SOverlay::Slot().Padding(12.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				MakeText(22, TAttribute<FText>::CreateLambda([State]() { return FText::AsNumber(State->GrenadeCount); }), Color)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				MakeIcon("Grenade", Color)
			]
		]
	];
}

// ---- Weapon ----

void SHudWeapon::Construct(const FArguments& InArgs)
{
	const FHudState* State = InArgs._State;
	const auto ShownWhile = [State](bool bLauncher)
	{
		return TAttribute<EVisibility>::CreateLambda([State, bLauncher]() { return State->bLauncherHeld == bLauncher ? EVisibility::HitTestInvisible : EVisibility::Collapsed; });
	};
	const TAttribute<FSlateColor> GunColor = TAttribute<FSlateColor>::CreateLambda([State]()
	{
		const bool bLow = State->MagazineAmmo <= (State->bLauncherHeld ? 0 : LowMagazine) && !State->bReloading;
		return FSlateColor(bLow ? HudStyle::Flash(State->Time, HudStyle::Foe, HudStyle::Text) : HudStyle::Text);
	});

	// The scope shows the magazine itself.
	const TSharedRef<SHorizontalBox> Rounds = SNew(SHorizontalBox)
		.Visibility_Lambda([State]() { return State->IsInScope() ? EVisibility::Hidden : EVisibility::HitTestInvisible; });
	for (const bool bLauncher : { false, true })
	{
		const int32 Size = bLauncher ? USweepSnipeSettings::Get().LauncherMagazineSize : USweepSnipeSettings::Get().MagazineSize;
		for (int32 Round = 0; Round < Size; ++Round)
		{
			// The last rounds left are the ones nearest the right, under the stock.
			Rounds->AddSlot().AutoWidth()
			[
				SNew(SBox).Padding(10.f, 0.f).Visibility(ShownWhile(bLauncher))
				[
					MakeIcon(bLauncher ? "Rocket" : "Cartridge", TAttribute<FSlateColor>::CreateLambda([State, Round]()
					{
						if (State->bReloading)
						{
							return FSlateColor(HudStyle::Flash(State->Time, HudStyle::Main, HudStyle::Empty));
						}
						return FSlateColor(State->MagazineSize - Round <= State->MagazineAmmo ? HudStyle::Text : HudStyle::Empty);
					}))
				]
			];
		}
	}

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
			[
				MakeText(26, TAttribute<FText>::CreateLambda([State]() { return FText::AsNumber(State->ReserveAmmo); }),
					TAttribute<FSlateColor>::CreateLambda([State]() { return FSlateColor(State->ReserveAmmo > 0 ? HudStyle::Text : HudStyle::Foe); }))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).Visibility(ShownWhile(false))
				[
					MakeIcon("Rifle", GunColor)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).Visibility(ShownWhile(true))
				[
					MakeIcon("Launcher", GunColor)
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 10.f, 0.f, 0.f)
		[
			Rounds
		]
		// The other gun, and the key that brings it out.
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 16.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			.Visibility_Lambda([State]() { return State->bLauncherCarried && !State->IsInScope() ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
			[
				MakeText(14, UKeyBinds::Get().GetKeyText(EKeyBind::SwitchWeapon), FSlateColor(HudStyle::Main))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).Visibility(ShownWhile(true))
				[
					MakeIcon("RifleSmall", FSlateColor(HudStyle::Main))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).Visibility(ShownWhile(false))
				[
					MakeIcon("LauncherSmall", FSlateColor(HudStyle::Main))
				]
			]
		]
	];
}

// ---- Score board ----

void SHudScoreboard::Construct(const FArguments& InArgs)
{
	const FHudState* State = InArgs._State;
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
		[
			MakeText(22, TAttribute<FText>::CreateLambda([State]() { return State->Clock; }))
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 0.f, 0.f, 6.f)
		[
			MakeText(18, TAttribute<FText>::CreateLambda([State]() { return State->Mode; }))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
		[
			MakeRow(State, 0)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
		[
			MakeRow(State, 1)
		]
	];
}

TSharedRef<SWidget> SHudScoreboard::MakeRow(const FHudState* State, int32 Row) const
{
	constexpr float BarWidth = 200.f;
	constexpr float BarHeight = 24.f;
	auto RowColor = [State, Row](float Opacity)
	{
		return TAttribute<FSlateColor>::CreateLambda([State, Row, Opacity]()
		{
			return FSlateColor((State->Scores[Row].bMine ? HudStyle::Shield : HudStyle::Foe).CopyWithNewOpacity(Opacity));
		});
	};
	return SNew(SHorizontalBox)
		// Empty until there's an opponent.
		.Visibility_Lambda([State, Row]() { return State->Scores[Row].bPresent ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
		+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Center)
		[
			SNew(SImage)
			.Image(HudStyle::Brush("Arrow"))
			.ColorAndOpacity(HudStyle::Text)
			.Visibility_Lambda([State, Row]() { return State->Scores[Row].bMine ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 8.f, 0.f)
		[
			SNew(SBox).MinDesiredWidth(18.f).HAlign(HAlign_Right)
			[
				MakeText(18, TAttribute<FText>::CreateLambda([State, Row]() { return FText::AsNumber(State->Scores[Row].Kills); }))
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(BarWidth).HeightOverride(BarHeight)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SImage).Image(MenuStyle::White()).ColorAndOpacity(RowColor(0.3f))
				]
				+ SOverlay::Slot().HAlign(HAlign_Left)
				[
					SNew(SBox).WidthOverride_Lambda([State, Row]()
					{
						return FOptionalSize(BarWidth * FMath::Clamp(float(State->Scores[Row].Kills) / State->KillsToWin, 0.f, 1.f));
					})
					[
						SNew(SImage).Image(MenuStyle::White()).ColorAndOpacity(RowColor(0.9f))
					]
				]
			]
		];
}

// ---- Score screen ----

#define LOCTEXT_NAMESPACE "SweepSnipeHud"

namespace
{
	/** A name and four numbers, in the same columns for the headings and every row. */
	TSharedRef<SWidget> MakeScoreColumns(const TSharedRef<STextBlock>& Name, const TSharedRef<STextBlock>& Kills, const TSharedRef<STextBlock>& Deaths,
		const TSharedRef<STextBlock>& Assists, const TSharedRef<STextBlock>& Kda)
	{
		constexpr float NameWidth = 380.f;
		constexpr float NumberWidth = 110.f;
		Name->SetOverflowPolicy(ETextOverflowPolicy::Ellipsis);
		const TSharedRef<SHorizontalBox> Columns = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(NameWidth)[ Name ]
			];
		for (const TSharedRef<STextBlock>& Number : { Kills, Deaths, Assists, Kda })
		{
			Columns->AddSlot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(NumberWidth).HAlign(HAlign_Center)[ Number ]
			];
		}
		return Columns;
	}
}

void SHudScoreScreen::Construct(const FArguments& InArgs)
{
	State = InArgs._State;
	const FHudState* S = State;
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SImage).Image(MenuStyle::White()).ColorAndOpacity(HudStyle::Shadow.CopyWithNewOpacity(0.8f))
		]
		+ SOverlay::Slot().Padding(24.f, 18.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(12.f, 0.f, 12.f, 14.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					MakeText(22, TAttribute<FText>::CreateLambda([S]() { return S->bDuel ? S->Mode : LOCTEXT("Scores", "Scores"); }))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakeText(22, TAttribute<FText>::CreateLambda([S]() { return S->bDuel ? S->Clock : FText::GetEmpty(); }))
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(12.f, 0.f, 12.f, 4.f)
			[
				MakeScoreColumns(MakeText(14, LOCTEXT("Player", "Player")), MakeText(14, LOCTEXT("Kills", "Kills")),
					MakeText(14, LOCTEXT("Deaths", "Deaths")), MakeText(14, LOCTEXT("Assists", "Assists")), MakeText(14, LOCTEXT("Kda", "KDA")))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SAssignNew(Rows, SVerticalBox)
			]
		]
	];
}

void SHudScoreScreen::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	while (Rows->NumSlots() < State->ScoreLines.Num())
	{
		const int32 Row = Rows->NumSlots();
		Rows->AddSlot().AutoHeight().Padding(0.f, 1.f)[ MakeRow(Row) ];
	}
}

TSharedRef<SWidget> SHudScoreScreen::MakeRow(int32 Row) const
{
	const FHudState* S = State;
	auto Line = [S, Row]() { return S->ScoreLines.IsValidIndex(Row) ? S->ScoreLines[Row] : FScoreLine(); };
	auto Number = [Line](int32 FScoreLine::* Field)
	{
		return MakeText(18, TAttribute<FText>::CreateLambda([Line, Field]() { return FText::AsNumber(Line().*Field); }), FSlateColor(MenuStyle::Text));
	};
	const TSharedRef<SWidget> Bar = SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SImage).Image(MenuStyle::White())
			.ColorAndOpacity_Lambda([Line]() { return FSlateColor(Line().bMine ? HudStyle::OwnRow : Line().bFriendly ? HudStyle::FriendlyRow : HudStyle::FoeRow); })
		]
		+ SOverlay::Slot().Padding(12.f, 5.f)
		[
			MakeScoreColumns(MakeText(18, TAttribute<FText>::CreateLambda([Line]() { return FText::FromString(Line().Name); }), FSlateColor(MenuStyle::Text)),
				Number(&FScoreLine::Kills), Number(&FScoreLine::Deaths), Number(&FScoreLine::Assists),
				MakeText(18, TAttribute<FText>::CreateLambda([Line]() { return FText::AsCultureInvariant(FormatKda(Line().GetKda())); }), FSlateColor(MenuStyle::Text)))
		];
	return SNew(SVerticalBox)
		.Visibility_Lambda([S, Row]() { return S->ScoreLines.IsValidIndex(Row) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		// A line across the gap between one team and the next.
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)
		[
			SNew(SBox).HeightOverride(2.f)
			.Visibility_Lambda([S, Row]()
			{
				const bool bNewTeam = Row > 0 && S->ScoreLines.IsValidIndex(Row) && S->ScoreLines[Row].Team != S->ScoreLines[Row - 1].Team;
				return bNewTeam ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
			[
				SNew(SImage).Image(MenuStyle::White()).ColorAndOpacity(HudStyle::Text.CopyWithNewOpacity(0.5f))
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Bar
		];
}

#undef LOCTEXT_NAMESPACE

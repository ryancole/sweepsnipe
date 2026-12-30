// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SGlobe.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Online/StatsService.h"
#include "Rendering/DrawElements.h"

namespace
{
	/** Made by scripts/editor/create_globe.py. */
	const TCHAR* GlobeMaterialPath = TEXT("/Game/SweepSnipe/Effects/M_Globe.M_Globe");
	const TCHAR* DotMaterialPath = TEXT("/Game/SweepSnipe/Effects/M_GlobeDot.M_GlobeDot");
	constexpr float FadeSeconds = 1.4f;
	/** For the whole way around. */
	constexpr float TurnSeconds = 240.f;
	/** The longitude in the middle at first: over Africa, with the Atlantic and the Americas to come, not the empty Pacific. */
	constexpr float FirstTurn = 0.6f;
	/** How large it is when it starts to appear. It grows to 1. */
	constexpr float FirstScale = 0.86f;

	// The same as in M_Globe: where the globe is, in heights of the box, and how its axis leans, in degrees.
	constexpr float Radius = 0.64f;
	constexpr float FromRight = 0.52f;
	constexpr float FromTop = 0.38f;
	constexpr float LeanDegrees = -20.f;
	constexpr float TipDegrees = 22.f;

	/** Across with their glow, for a box 1080 high. */
	constexpr float SmallestDot = 22.f;
	constexpr float LargestDot = 60.f;
	/** Warm, against all that blue. */
	const FLinearColor DotColor(1.f, 0.5f, 0.1f);
}

FGlobePoint FGlobePoint::At(double Latitude, double Longitude, float Turn, float Scale, float Aspect)
{
	float SinLatitude, CosLatitude, SinLongitude, CosLongitude, SinLean, CosLean, SinTip, CosTip;
	FMath::SinCos(&SinLatitude, &CosLatitude, float(FMath::DegreesToRadians(Latitude)));
	FMath::SinCos(&SinLongitude, &CosLongitude, float(FMath::DegreesToRadians(Longitude)) - Turn);
	FMath::SinCos(&SinLean, &CosLean, FMath::DegreesToRadians(LeanDegrees));
	FMath::SinCos(&SinTip, &CosTip, FMath::DegreesToRadians(TipDegrees));
	const FVector3f OnEarth(CosLatitude * SinLongitude, SinLatitude, CosLatitude * CosLongitude);
	const FVector2f Tipped(OnEarth.X, OnEarth.Y * CosTip - OnEarth.Z * SinTip);
	const FVector2f Up(Tipped.X * CosLean + Tipped.Y * SinLean, Tipped.Y * CosLean - Tipped.X * SinLean);
	return { FVector2f(Aspect - FromRight + Up.X * Radius * Scale, FromTop - Up.Y * Radius * Scale), OnEarth.Y * SinTip + OnEarth.Z * CosTip };
}

void SGlobe::SetDots(const TArray<FGlobeDot>& NewDots)
{
	Dots = NewDots;
}

void SGlobe::Construct(const FArguments& InArgs)
{
	IsShown = InArgs._IsShown;
	SetVisibility(EVisibility::HitTestInvisible);
	SetCanTick(true);
}

void SGlobe::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	const bool bShow = IsShown.Get();
	if (bShow && !Material)
	{
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, GlobeMaterialPath))
		{
			Material.Reset(UMaterialInstanceDynamic::Create(Base, GetTransientPackage()));
			Brush.SetResourceObject(Material.Get());
		}
		DotMaterial.Reset(LoadObject<UMaterialInterface>(nullptr, DotMaterialPath));
		DotBrush.SetResourceObject(DotMaterial.Get());
		return; // Loading took a while, which isn't part of the fade.
	}
	if (bShow && Shown <= 0.f)
	{
		Turn = FirstTurn;
	}
	Shown = FMath::Clamp(Shown + (bShow ? InDeltaTime : -InDeltaTime) / FadeSeconds, 0.f, 1.f);
	if (Shown > 0.f)
	{
		DotsShown = Dots.IsEmpty() ? 0.f : FMath::Min(DotsShown + InDeltaTime / FadeSeconds, 1.f);
		Time = FMath::Fmod(Time + InDeltaTime, 3600.f);
		// The Earth turns to the east, so what's in the middle is ever further west.
		Turn = FMath::UnwindRadians(Turn - InDeltaTime * UE_TWO_PI / TurnSeconds);
	}
}

int32 SGlobe::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2f Size(AllottedGeometry.GetLocalSize());
	if (!Material || Shown <= 0.f || Size.Y <= 0.f)
	{
		return LayerId;
	}
	const float Eased = FMath::SmoothStep(0.f, 1.f, Shown);
	Material->SetScalarParameterValue(TEXT("Aspect"), Size.X / Size.Y);
	Material->SetScalarParameterValue(TEXT("Turn"), Turn);
	Material->SetScalarParameterValue(TEXT("Scale"), FMath::Lerp(FirstScale, 1.f, Eased));
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), &Brush, ESlateDrawEffect::None,
		InWidgetStyle.GetColorAndOpacityTint() * FLinearColor(1.f, 1.f, 1.f, Eased));
	if (!DotMaterial || DotsShown <= 0.f)
	{
		return LayerId;
	}
	for (int32 Index = 0; Index < Dots.Num(); ++Index)
	{
		const FGlobeDot& Dot = Dots[Index];
		const FGlobePoint Point = FGlobePoint::At(Dot.Latitude, Dot.Longitude, Turn, FMath::Lerp(FirstScale, 1.f, Eased), Size.X / Size.Y);
		if (Point.Facing <= 0.f)
		{
			continue;
		}
		// Each at its own moment.
		const float Pulse = 0.8f + 0.2f * FMath::Sin(1.7f * Time + 2.4f * Index);
		const float Across = FMath::Lerp(SmallestDot, LargestDot, Dot.Weight) * Size.Y / 1080.f;
		const float Opacity = Eased * DotsShown * Pulse * FMath::SmoothStep(0.f, 0.3f, Point.Facing) * FMath::Lerp(0.65f, 1.f, Dot.Weight);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(FVector2f(Across, Across), FSlateLayoutTransform(Point.Position * Size.Y - 0.5f * FVector2f(Across, Across))), &DotBrush,
			ESlateDrawEffect::None, InWidgetStyle.GetColorAndOpacityTint() * DotColor.CopyWithNewOpacity(Opacity));
	}
	return LayerId + 1;
}

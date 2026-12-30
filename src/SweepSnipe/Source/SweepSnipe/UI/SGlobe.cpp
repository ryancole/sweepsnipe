// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SGlobe.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/DrawElements.h"

namespace
{
	/** Made by scripts/editor/create_globe.py. */
	const TCHAR* GlobeMaterialPath = TEXT("/Game/SweepSnipe/Effects/M_Globe.M_Globe");
	constexpr float FadeSeconds = 1.4f;
	/** For the whole way around. */
	constexpr float TurnSeconds = 240.f;
	/** The longitude in the middle at first: over Africa, with the Atlantic and the Americas to come, not the empty Pacific. */
	constexpr float FirstTurn = 0.6f;
	/** How large it is when it starts to appear. It grows to 1. */
	constexpr float FirstScale = 0.86f;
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
		return; // Loading took a while, which isn't part of the fade.
	}
	if (bShow && Shown <= 0.f)
	{
		Turn = FirstTurn;
	}
	Shown = FMath::Clamp(Shown + (bShow ? InDeltaTime : -InDeltaTime) / FadeSeconds, 0.f, 1.f);
	if (Shown > 0.f)
	{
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
	return LayerId;
}

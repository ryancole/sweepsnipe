// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SLoadingScreen.h"
#include "HAL/PlatformTime.h"
#include "Rendering/DrawElements.h"
#include "UI/MenuStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

using namespace SweepSnipe;

namespace
{
	/** A thin line with a highlight sweeping across it. */
	class SSweepBar : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSweepBar) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs) {}

		virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override { return FVector2D(420.0, 3.0); }

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
			FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override
		{
			constexpr double PeriodSeconds = 1.6;
			constexpr float SweepFraction = 0.25f;
			const FVector2f Size(Geometry.GetLocalSize());
			const FLinearColor Tint = WidgetStyle.GetColorAndOpacityTint();
			FSlateDrawElement::MakeBox(Out, LayerId, Geometry.ToPaintGeometry(), MenuStyle::White(), ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, 0.1f) * Tint);

			const float Phase = float(FMath::Fmod(FPlatformTime::Seconds(), PeriodSeconds) / PeriodSeconds);
			const float Center = FMath::Lerp(-SweepFraction, 1.f + SweepFraction, Phase);
			const float Left = FMath::Clamp(Center - 0.5f * SweepFraction, 0.f, 1.f) * Size.X;
			const float Right = FMath::Clamp(Center + 0.5f * SweepFraction, 0.f, 1.f) * Size.X;
			if (Right > Left)
			{
				FSlateDrawElement::MakeBox(Out, LayerId + 1, Geometry.ToPaintGeometry(FVector2f(Right - Left, Size.Y), FSlateLayoutTransform(FVector2f(Left, 0.f))),
					MenuStyle::White(), ESlateDrawEffect::None, MenuStyle::Accent * Tint);
			}
			return LayerId + 1;
		}
	};
}

void SLoadingScreen::Construct(const FArguments& InArgs)
{
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SImage).Image(MenuStyle::White()).ColorAndOpacity(MenuStyle::Background)
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(80.f, 0.f, 0.f, 80.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(InArgs._Title).Font(MenuStyle::Font(40)).ColorAndOpacity(MenuStyle::Text)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 14.f)
			[
				SNew(SSweepBar)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(InArgs._Status).Font(MenuStyle::Font(14, false)).ColorAndOpacity(MenuStyle::Dim)
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 80.f, 70.f)
		[
			SNew(SBox).Visibility(InArgs._CancelVisibility).WidthOverride(140.f)
			[
				SNew(SMenuButton).Label(NSLOCTEXT("SweepSnipeMenu", "CancelJoin", "Cancel")).OnClicked(InArgs._OnCancel)
			]
		]
	];
}

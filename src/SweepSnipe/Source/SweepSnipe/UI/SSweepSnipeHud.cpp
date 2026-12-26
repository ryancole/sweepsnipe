// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SSweepSnipeHud.h"
#include "GameFramework/PlayerController.h"
#include "UI/HudStyle.h"
#include "UI/HudWidgets.h"
#include "UI/MenuStyle.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SSafeZone.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

using namespace SweepSnipe;

#define LOCTEXT_NAMESPACE "SweepSnipeHud"

namespace
{
	/** How far the corner parts lean, as if on the inside of a visor: down per unit across. */
	constexpr float Lean = 0.05f;

	TOptional<FSlateRenderTransform> Leaning(float Slope)
	{
		return FSlateRenderTransform(FShear2f(0.f, Slope));
	}
}

void SSweepSnipeHud::Construct(const FArguments& InArgs)
{
	PlayerController = InArgs._PlayerController;
	SetVisibility(EVisibility::HitTestInvisible);

	const FHudState* S = &State;
	const TAttribute<EVisibility> WhileAlive = TAttribute<EVisibility>::CreateLambda([S]() { return S->bAlive ? EVisibility::HitTestInvisible : EVisibility::Hidden; });
	const TAttribute<EVisibility> InDuel = TAttribute<EVisibility>::CreateLambda([S]() { return S->bDuel && !S->IsInScope() ? EVisibility::HitTestInvisible : EVisibility::Hidden; });
	const TAttribute<EVisibility> Unscoped = TAttribute<EVisibility>::CreateLambda([S]() { return S->bAlive && !S->bScoped ? EVisibility::HitTestInvisible : EVisibility::Hidden; });
	// Taking damage while scoped has to show, so the shield only hides when it has nothing to say.
	const TAttribute<EVisibility> ShieldVisible = TAttribute<EVisibility>::CreateLambda([S]()
	{
		return S->bAlive && (!S->bScoped || S->ShieldFraction < 1.f) ? EVisibility::HitTestInvisible : EVisibility::Hidden;
	});
	const TAttribute<EVisibility> ScoresVisible = TAttribute<EVisibility>::CreateLambda([S]() { return S->bScoresShown ? EVisibility::HitTestInvisible : EVisibility::Collapsed; });
	constexpr float Edge = 48.f;

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SHudReticle).State(S)
		]
		+ SOverlay::Slot()
		[
			SNew(SSafeZone)
			[
				SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, 32.f, 0.f, 0.f)
				[
					SNew(SHudShieldBar).State(S).Visibility(ShieldVisible)
				]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(Edge, Edge, 0.f, 0.f)
				[
					SNew(SHudGrenades).State(S).Visibility(WhileAlive).RenderTransform(Leaning(Lean)).RenderTransformPivot(FVector2D(0.5, 0.5))
				]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, Edge, Edge, 0.f)
				[
					SNew(SHudWeapon).State(S).Visibility(WhileAlive).RenderTransform(Leaning(-Lean)).RenderTransformPivot(FVector2D(0.5, 0.5))
				]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(Edge, 0.f, 0.f, Edge)
				[
					SNew(SHorizontalBox).Visibility(Unscoped)
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SHudMotionTracker).State(S)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
					[
						SNew(STextBlock)
						.Text_Lambda([S]() { return FText::Format(LOCTEXT("Metres", "{0}m"), FMath::RoundToInt(S->TrackerRangeMetres)); })
						.Font(MenuStyle::Font(16))
						.ColorAndOpacity(HudStyle::Text)
						.ShadowOffset(FVector2D(1.0, 1.0))
						.ShadowColorAndOpacity(HudStyle::Shadow)
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0.f, 0.f, Edge, Edge)
				[
					SNew(SHudScoreboard).State(S).Visibility(InDuel).RenderTransform(Leaning(Lean)).RenderTransformPivot(FVector2D(0.5, 0.5))
				]
				+ SOverlay::Slot()
				[
					MakeMessages()
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SHudScoreScreen).State(S).Visibility(ScoresVisible)
				]
			]
		]
	];
}

TSharedRef<SWidget> SSweepSnipeHud::MakeMessages() const
{
	const FHudState* S = &State;
	auto Line = [](int32 Size, TAttribute<FText> Text, TAttribute<FSlateColor> Color)
	{
		return SNew(STextBlock)
			.Text(MoveTemp(Text))
			.Font(MenuStyle::Font(Size))
			.ColorAndOpacity(MoveTemp(Color))
			.ShadowOffset(FVector2D(1.0, 1.0))
			.ShadowColorAndOpacity(HudStyle::Shadow);
	};
	return SNew(SConstraintCanvas)
		.Visibility_Lambda([S]() { return S->bScoresShown ? EVisibility::Hidden : EVisibility::HitTestInvisible; })
		// Above the crosshair, or above the scope's window.
		+ SConstraintCanvas::Slot().Anchors(FAnchors(0.5f, 0.5f)).Alignment(FVector2D(0.5, 0.0)).AutoSize(true)
		.Offset(TAttribute<FMargin>::CreateLambda([S]() { return FMargin(0.f, S->IsInScope() ? -350.f : -160.f, 0.f, 0.f); }))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				Line(30, TAttribute<FText>::CreateLambda([S]() { return S->Message; }), TAttribute<FSlateColor>::CreateLambda([S]() { return FSlateColor(S->MessageColor); }))
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 0.f)
			[
				Line(16, TAttribute<FText>::CreateLambda([S]() { return S->Detail; }), FSlateColor(HudStyle::Text))
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 0.f)
			[
				Line(16, TAttribute<FText>::CreateLambda([S]() { return S->SecondDetail; }), FSlateColor(HudStyle::Text))
			]
		]
		// Just below the crosshair and its hit marker.
		+ SConstraintCanvas::Slot().Anchors(FAnchors(0.5f, 0.5f)).Alignment(FVector2D(0.5, 0.0)).Offset(FMargin(0.f, 70.f, 0.f, 0.f)).AutoSize(true)
		[
			Line(20, TAttribute<FText>::CreateLambda([S]() { return S->MeleeKill; }), FSlateColor(HudStyle::Good))
		]
		// Low on the screen: the death camera keeps the corpse in the middle.
		+ SConstraintCanvas::Slot().Anchors(FAnchors(0.5f, 0.8f)).Alignment(FVector2D(0.5, 0.0)).Offset(FMargin(0.f)).AutoSize(true)
		[
			Line(28, TAttribute<FText>::CreateLambda([S]() { return S->bDead ? LOCTEXT("Dead", "DEAD") : FText::GetEmpty(); }), FSlateColor(HudStyle::Foe))
		];
}

void SSweepSnipeHud::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (const APlayerController* PC = PlayerController.Get(); PC && PC->GetWorld())
	{
		State.Update(*PC);
	}
}

#undef LOCTEXT_NAMESPACE

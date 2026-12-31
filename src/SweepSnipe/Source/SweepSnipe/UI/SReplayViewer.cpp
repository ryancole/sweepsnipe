// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SReplayViewer.h"
#include "Game/SweepSnipeGameState.h"
#include "Rendering/DrawElements.h"
#include "Replay/SweepSnipeReplayController.h"
#include "Styling/CoreStyle.h"
#include "UI/HudMath.h"
#include "UI/MenuStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SweepSnipeReplay"

using namespace SweepSnipe;

namespace
{
	/** The replay from start to end. Click or drag to go somewhere. Kills are marked, special ones taller, and named under the pointer. */
	class SReplayTimeline : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SReplayTimeline) {}
			SLATE_ARGUMENT(TWeakObjectPtr<ASweepSnipeReplayController>, Controller)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			Controller = InArgs._Controller;
			SetToolTipText(TAttribute<FText>::CreateSP(this, &SReplayTimeline::GetTip));
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(400.0, 34.0); }

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect, FSlateWindowElementList& Out,
			int32 LayerId, const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override
		{
			const ASweepSnipeReplayController* Viewer = Controller.Get();
			const float Total = Viewer ? Viewer->GetTotalTime() : 0.f;
			if (Total <= 0.f)
			{
				return LayerId;
			}
			const FVector2f Size(Geometry.GetLocalSize());
			const auto Box = [&](int32 Layer, float X, float Y, float Width, float Height, const FLinearColor& Color)
			{
				FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(FVector2f(Width, Height), FSlateLayoutTransform(FVector2f(X, Y))), MenuStyle::White(), ESlateDrawEffect::None, Color);
			};
			constexpr float Bar = 6.f;
			const float BarTop = Size.Y - Bar - 4.f;
			const float Now = FMath::Clamp(Viewer->GetTime() / Total, 0.f, 1.f) * Size.X;
			Box(LayerId, 0.f, BarTop, Size.X, Bar, MenuStyle::Dim.CopyWithNewOpacity(0.5f));
			Box(LayerId + 1, 0.f, BarTop, Now, Bar, MenuStyle::Text);
			if (const Replay::FClip& Clip = Viewer->GetClip(); !Clip.IsEmpty())
			{
				Box(LayerId + 1, Clip.Start / Total * Size.X, BarTop - 2.f, (Clip.End - Clip.Start) / Total * Size.X, Bar + 4.f, MenuStyle::Current.CopyWithNewOpacity(0.75f));
			}
			for (const Replay::FCameraPoint& Point : Viewer->GetClip().Points)
			{
				Box(LayerId + 2, Point.Time / Total * Size.X - 2.f, BarTop + 1.f, 4.f, 4.f, FLinearColor::White);
			}
			for (const Replay::FKill& Kill : Viewer->GetKills())
			{
				const float Height = Kill.Highlight ? 18.f : 10.f;
				Box(LayerId + 2, Kill.Time / Total * Size.X - 2.f, BarTop - Height, 4.f, Height, Viewer->GetColor(Kill.Killer));
			}
			Box(LayerId + 3, Now - 1.5f, 0.f, 3.f, Size.Y, MenuStyle::Text);
			return LayerId + 3;
		}

		virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override
		{
			if (Event.GetEffectingButton() != EKeys::LeftMouseButton)
			{
				return FReply::Unhandled();
			}
			GoTo(Geometry, Event);
			return FReply::Handled().CaptureMouse(SharedThis(this));
		}

		virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override
		{
			PointerAt = float(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()).X / FMath::Max(Geometry.GetLocalSize().X, 1.0));
			PixelsWide = Geometry.GetLocalSize().X;
			if (HasMouseCapture())
			{
				GoTo(Geometry, Event);
				return FReply::Handled();
			}
			return FReply::Unhandled();
		}

		virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override
		{
			return HasMouseCapture() ? FReply::Handled().ReleaseMouseCapture() : FReply::Unhandled();
		}

	private:
		void GoTo(const FGeometry& Geometry, const FPointerEvent& Event) const
		{
			if (ASweepSnipeReplayController* Viewer = Controller.Get(); Viewer && !Viewer->IsExporting())
			{
				const double Share = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()).X / FMath::Max(Geometry.GetLocalSize().X, 1.0);
				Viewer->GoTo(float(FMath::Clamp(Share, 0.0, 1.0)) * Viewer->GetTotalTime());
			}
		}

		FText GetTip() const
		{
			const ASweepSnipeReplayController* Viewer = Controller.Get();
			if (!Viewer)
			{
				return FText::GetEmpty();
			}
			const float Time = PointerAt * Viewer->GetTotalTime();
			// Whichever kill is under the pointer, or a few pixels off.
			const float Slack = 6.f / FMath::Max(PixelsWide, 1.f) * Viewer->GetTotalTime();
			const Replay::FKill* Nearest = nullptr;
			for (const Replay::FKill& Kill : Viewer->GetKills())
			{
				if (FMath::Abs(Kill.Time - Time) <= Slack && (!Nearest || FMath::Abs(Kill.Time - Time) < FMath::Abs(Nearest->Time - Time)))
				{
					Nearest = &Kill;
				}
			}
			const FText Clock = FText::AsCultureInvariant(FormatClock(Nearest ? Nearest->Time : Time));
			return Nearest ? FText::Format(LOCTEXT("Tip", "{0}  {1}"), Clock, Nearest->GetLabel()) : Clock;
		}

		TWeakObjectPtr<ASweepSnipeReplayController> Controller;
		/** From 0 to 1 along it. */
		float PointerAt = 0.f;
		float PixelsWide = 1.f;
	};

	TSharedRef<STextBlock> Line(TAttribute<FText> Text, int32 Size)
	{
		return SNew(STextBlock).Text(MoveTemp(Text)).Font(MenuStyle::Font(Size)).ColorAndOpacity(MenuStyle::Text)
			.ShadowOffset(FVector2D(1.0, 1.0)).ShadowColorAndOpacity(MenuStyle::Background);
	}
}

void SReplayViewer::Construct(const FArguments& InArgs)
{
	Controller = InArgs._Controller;
	SetVisibility(TAttribute<EVisibility>::CreateLambda([Weak = Controller]() { return Weak.IsValid() && Weak->IsBarShown() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; }));

	const auto Read = [Weak = Controller](auto Get, auto Default)
	{
		using TValue = decltype(Default);
		return TAttribute<TValue>::CreateLambda([Weak, Get, Default]() -> TValue { return Weak.IsValid() ? Get(*Weak) : Default; });
	};
	const auto Camera = [&Read](EReplayCamera Which) { return Read([Which](const ASweepSnipeReplayController& Viewer) { return Viewer.GetCamera() == Which; }, false); };
	const TAttribute<bool> Never(false);
	const TAttribute<FLinearColor> Plain(MenuStyle::Text);
	const auto Gap = []() { return SNew(SSpacer).Size(FVector2D(22.0, 1.0)); };

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 0.f, Height + 14.f)
		[
			SNew(SVerticalBox).Visibility(EVisibility::HitTestInvisible)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				Line(TAttribute<FText>::CreateSP(this, &SReplayViewer::GetNews), 20)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)
			[
				Line(Read([](const ASweepSnipeReplayController& Viewer) { return Viewer.GetNotice(); }, FText()), 15)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)
			[
				Line(Read([](const ASweepSnipeReplayController& Viewer) { return Viewer.GetShotText(); }, FText()), 13)
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top)
		[
			MakeTeamButtons()
		]
		+ SOverlay::Slot().VAlign(VAlign_Bottom)
		[
			SNew(SBox).HeightOverride(Height)
			[
				SNew(SBorder).BorderImage(MenuStyle::White()).BorderBackgroundColor(MenuStyle::Background.CopyWithNewOpacity(0.78f)).Padding(FMargin(48.f, 10.f, 48.f, 10.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SReplayTimeline).Controller(Controller)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()
						[
							MakeButton(Read([](const ASweepSnipeReplayController& Viewer) { return Viewer.IsPaused() ? LOCTEXT("Play", "Play") : LOCTEXT("Pause", "Pause"); }, FText()),
								LOCTEXT("SpaceKey", "Space"), Never, Plain, [](ASweepSnipeReplayController& Viewer) { Viewer.TogglePause(); })
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f)
						[
							SNew(SBox).MinDesiredWidth(96.f)
							[
								Line(Read([](const ASweepSnipeReplayController& Viewer)
								{
									return FText::AsCultureInvariant(FString::Printf(TEXT("%s / %s"), *FormatClock(Viewer.GetTime()), *FormatClock(Viewer.GetTotalTime())));
								}, FText()), 14)
							]
						]
						+ SHorizontalBox::Slot().AutoWidth()[MakeButton(LOCTEXT("Slower", "Slower"), LOCTEXT("DownKey", "Down"), Never, Plain, [](ASweepSnipeReplayController& Viewer) { Viewer.ChangeSpeed(-1); })]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(SBox).MinDesiredWidth(44.f).HAlign(HAlign_Center)
							[
								Line(Read([](const ASweepSnipeReplayController& Viewer) { return Replay::FormatSpeed(Viewer.GetSpeed()); }, FText()), 14)
							]
						]
						+ SHorizontalBox::Slot().AutoWidth()[MakeButton(LOCTEXT("Faster", "Faster"), LOCTEXT("UpKey", "Up"), Never, Plain, [](ASweepSnipeReplayController& Viewer) { Viewer.ChangeSpeed(1); })]
						+ SHorizontalBox::Slot().AutoWidth()[Gap()]
						+ SHorizontalBox::Slot().AutoWidth()[MakeButton(LOCTEXT("LastKill", "Last kill"), LOCTEXT("PKey", "P"), Never, Plain, [](ASweepSnipeReplayController& Viewer) { Viewer.GoToKill(false); })]
						+ SHorizontalBox::Slot().AutoWidth()[MakeButton(LOCTEXT("NextKill", "Next kill"), LOCTEXT("NKey", "N"), Never, Plain, [](ASweepSnipeReplayController& Viewer) { Viewer.GoToKill(true); })]
						+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(SSpacer)]
						+ SHorizontalBox::Slot().AutoWidth()[MakeButton(LOCTEXT("FreeCamera", "Free camera"), LOCTEXT("ZeroKey", "0"), Camera(EReplayCamera::Free), Plain, [](ASweepSnipeReplayController& Viewer) { Viewer.SetCamera(EReplayCamera::Free); })]
						+ SHorizontalBox::Slot().AutoWidth()[MakePlayerButton(0, true)]
						+ SHorizontalBox::Slot().AutoWidth()[MakePlayerButton(1, true)]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							MakeButton(Read([](const ASweepSnipeReplayController& Viewer) { return Viewer.GetCamera() == EReplayCamera::Eyes ? LOCTEXT("FromBehind", "From behind") : LOCTEXT("ThroughEyes", "Through their eyes"); }, FText()),
								LOCTEXT("VKey", "V"), Never, Plain, [](ASweepSnipeReplayController& Viewer) { Viewer.SetCamera(Viewer.GetCamera() == EReplayCamera::Eyes ? EReplayCamera::Behind : EReplayCamera::Eyes); })
						]
						+ SHorizontalBox::Slot().AutoWidth()[Gap()]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							MakeButton(LOCTEXT("Sweeps", "Show sweeps"), LOCTEXT("BKey", "B"), Read([](const ASweepSnipeReplayController& Viewer) { return Viewer.AreSweepsShown(); }, false), Plain,
								[](ASweepSnipeReplayController& Viewer) { Viewer.ToggleSweeps(); })
						]
						+ SHorizontalBox::Slot().AutoWidth()[MakeButton(LOCTEXT("Leave", "Leave"), LOCTEXT("EscKey", "Esc"), Never, Plain, [](ASweepSnipeReplayController& Viewer) { Viewer.Leave(); })]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()[MakeButton(LOCTEXT("Highlight", "Highlight"), LOCTEXT("GKey", "G"), Never, Plain, [](ASweepSnipeReplayController& Viewer) { Viewer.SuggestClip(); })]
						+ SHorizontalBox::Slot().AutoWidth()[Gap()]
						+ SHorizontalBox::Slot().AutoWidth()[MakeButton(LOCTEXT("ClipStart", "Clip start"), LOCTEXT("IKey", "I"), Never, Plain, [](ASweepSnipeReplayController& Viewer) { Viewer.MarkStart(); })]
						+ SHorizontalBox::Slot().AutoWidth()[MakeButton(LOCTEXT("ClipEnd", "Clip end"), LOCTEXT("OKey", "O"), Never, Plain, [](ASweepSnipeReplayController& Viewer) { Viewer.MarkEnd(); })]
						+ SHorizontalBox::Slot().AutoWidth()[MakeButton(LOCTEXT("Point", "Camera point"), LOCTEXT("RKey", "R"), Never, Plain, [](ASweepSnipeReplayController& Viewer) { Viewer.AddPoint(); })]
						+ SHorizontalBox::Slot().AutoWidth()[Gap()]
						+ SHorizontalBox::Slot().AutoWidth()[MakeButton(LOCTEXT("PlayClip", "Play clip"), LOCTEXT("LKey", "L"), Never, Plain, [](ASweepSnipeReplayController& Viewer) { Viewer.PlayClip(); })]
						+ SHorizontalBox::Slot().AutoWidth()[MakeButton(LOCTEXT("SaveClip", "Save clip"), LOCTEXT("KKey", "K"), Never, Plain, [](ASweepSnipeReplayController& Viewer) { Viewer.SaveClip(); })]
						+ SHorizontalBox::Slot().AutoWidth()[MakeButton(LOCTEXT("Export", "Make video"), LOCTEXT("XKey", "X"), Never, Plain, [](ASweepSnipeReplayController& Viewer) { Viewer.ExportClip(); })]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							MakeButton(LOCTEXT("HideNames", "Hide others' names in it"), LOCTEXT("TKey", "T"), Read([](const ASweepSnipeReplayController& Viewer) { return Viewer.AreNamesHidden(); }, false), Plain,
								[](ASweepSnipeReplayController& Viewer) { Viewer.ToggleNames(); })
						]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
					[
						SNew(STextBlock).Font(MenuStyle::Font(10, false)).ColorAndOpacity(MenuStyle::Dim)
						.Text(Read([](const ASweepSnipeReplayController& Viewer)
						{
							return Viewer.GetCamera() == EReplayCamera::Free
								? LOCTEXT("FreeHints", "Backspace removes a camera point. Fly: W A S D, Q E. Look: hold the right button. Fly faster or slower: the wheel. Left and Right skip 5 s. H hides all this")
								: LOCTEXT("Hints", "Left and Right skip 5 s. H hides all this");
						}, FText()))
					]
				]
			]
		]
	];
}

TSharedRef<SWidget> SReplayViewer::MakeButton(TAttribute<FText> Label, TAttribute<FText> Key, TAttribute<bool> Lit, TAttribute<FLinearColor> Color, TFunction<void(ASweepSnipeReplayController&)> Do) const
{
	return SNew(SButton)
		.ButtonStyle(FCoreStyle::Get(), "NoBorder")
		.IsFocusable(false)
		.ContentPadding(FMargin(8.f, 3.f))
		.OnClicked_Lambda([Weak = Controller, Do = MoveTemp(Do)]()
		{
			if (ASweepSnipeReplayController* Viewer = Weak.Get(); Viewer && !Viewer->IsExporting())
			{
				Do(*Viewer);
			}
			return FReply::Handled();
		})
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(MoveTemp(Label)).Font(MenuStyle::Font(13)).ColorAndOpacity_Lambda([Color]() { return FSlateColor(Color.Get()); })
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(5.f, 0.f, 0.f, 0.f)
				[
					SNew(STextBlock).Text(MoveTemp(Key)).Font(MenuStyle::Font(10, false)).ColorAndOpacity(MenuStyle::Dim)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
			[
				SNew(SBox).HeightOverride(2.f)
				[
					SNew(SImage).Image(MenuStyle::White()).ColorAndOpacity_Lambda([Lit]() { return FSlateColor(Lit.Get() ? MenuStyle::Current : FLinearColor::Transparent); })
				]
			]
		];
}

TSharedRef<SWidget> SReplayViewer::MakePlayerButton(int32 Index, bool bInBar) const
{
	const auto Slot = [Weak = Controller, Index]() { return Weak.IsValid() ? Weak->GetSlotAt(Index) : INDEX_NONE; };
	return SNew(SBox)
		.Visibility_Lambda([Weak = Controller, Slot, bInBar]()
		{
			const bool bBar = Weak.IsValid() && Weak->GetSlots().Num() <= NumTeams;
			return Slot() != INDEX_NONE && bBar == bInBar ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
		})
		[
			MakeButton(
				TAttribute<FText>::CreateLambda([Weak = Controller, Slot]() { return Weak.IsValid() ? Weak->GetPlayerText(Slot()) : FText(); }),
				FText::AsNumber(Index + 1),
				TAttribute<bool>::CreateLambda([Weak = Controller, Slot]() { return Weak.IsValid() && Weak->GetCamera() != EReplayCamera::Free && Weak->GetFollowed() == Slot(); }),
				TAttribute<FLinearColor>::CreateLambda([Weak = Controller, Slot]() { return Weak.IsValid() ? Weak->GetColor(Slot()) : MenuStyle::Text; }),
				[Slot](ASweepSnipeReplayController& Viewer)
				{
					if (const int32 Whom = Slot(); Whom != INDEX_NONE)
					{
						Viewer.Follow(Whom);
					}
				})
		];
}

TSharedRef<SWidget> SReplayViewer::MakeTeamButtons() const
{
	const TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
	for (int32 Index = 0; Index < NumTeams * MaxTeamSize; ++Index)
	{
		Buttons->AddSlot().AutoWidth()[ MakePlayerButton(Index, false) ];
	}
	return SNew(SBorder).BorderImage(MenuStyle::White()).BorderBackgroundColor(MenuStyle::Background.CopyWithNewOpacity(0.78f)).Padding(FMargin(12.f, 4.f))
		.Visibility_Lambda([Weak = Controller]() { return Weak.IsValid() && Weak->GetSlots().Num() > NumTeams ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
		[
			Buttons
		];
}

FText SReplayViewer::GetNews() const
{
	const ASweepSnipeReplayController* Viewer = Controller.Get();
	const Replay::FKill* Kill = Viewer ? Viewer->GetRecentKill() : nullptr;
	if (!Kill)
	{
		return FText::GetEmpty();
	}
	if (Kill->Killer == INDEX_NONE)
	{
		return FText::Format(LOCTEXT("OwnDeath", "{0} died"), Viewer->GetPlayerText(Kill->Victim));
	}
	return FText::Format(LOCTEXT("KillNews", "{0} killed {1}: {2}"), Viewer->GetPlayerText(Kill->Killer), Viewer->GetPlayerText(Kill->Victim), Kill->GetLabel());
}

#undef LOCTEXT_NAMESPACE

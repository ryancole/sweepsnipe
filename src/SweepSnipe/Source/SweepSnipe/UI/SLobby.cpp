// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SLobby.h"
#include "Engine/World.h"
#include "Game/SweepSnipeGameState.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "Player/SweepSnipePlayerController.h"
#include "Rendering/DrawElements.h"
#include "Settings/SweepSnipeSettings.h"
#include "UI/HudStyle.h"
#include "UI/MenuStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SweepSnipeMenu"

using namespace SweepSnipe;

namespace
{
	/** The night blue everything here is tinted with. */
	const FLinearColor Wash(0.006f, 0.015f, 0.065f, 0.8f);
	const FLinearColor PanelTop(0.012f, 0.03f, 0.1f, 0.9f);
	const FLinearColor PanelBottom(0.003f, 0.007f, 0.03f, 0.94f);
	const FLinearColor Band(0.002f, 0.004f, 0.018f, 0.75f);
	const FLinearColor Info(0.3f, 0.43f, 0.66f, 1.f);
	const FLinearColor Line(0.1f, 0.2f, 0.45f, 0.6f);

	/** From the left edge of the panel to its text. */
	constexpr float Inset = 20.f;

	/** Top to bottom, from one colour to another. */
	class SFade : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SFade) {}
			SLATE_ARGUMENT(FLinearColor, Top)
			SLATE_ARGUMENT(FLinearColor, Bottom)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			Top = InArgs._Top;
			Bottom = InArgs._Bottom;
			SetVisibility(EVisibility::HitTestInvisible);
		}

		virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override { return FVector2D::ZeroVector; }

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
			FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override
		{
			const FVector2f Size(Geometry.GetLocalSize());
			const FLinearColor Tint = WidgetStyle.GetColorAndOpacityTint();
			// Stops across a horizontal line run down the box.
			FSlateDrawElement::MakeGradient(Out, LayerId, Geometry.ToPaintGeometry(),
				{ FSlateGradientStop(FVector2f::ZeroVector, Top * Tint), FSlateGradientStop(Size, Bottom * Tint) }, Orient_Horizontal);
			return LayerId;
		}

	private:
		FLinearColor Top;
		FLinearColor Bottom;
	};

	TSharedRef<SWidget> Fill(const FLinearColor& Color)
	{
		return SNew(SImage).Image(MenuStyle::White()).ColorAndOpacity(Color).Visibility(EVisibility::HitTestInvisible);
	}

	TSharedRef<SWidget> Rule()
	{
		return SNew(SBox).HeightOverride(2.f)[ Fill(Line) ];
	}

	TSharedRef<SWidget> InfoLine(const FText& Text)
	{
		return SNew(STextBlock).Text(Text.ToUpper()).Font(MenuStyle::Font(20, false)).ColorAndOpacity(Info);
	}

	/** A key and what it does. */
	TSharedRef<SWidget> KeyHint(const FText& Key, const FText& Action)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[ Fill(Info.CopyWithNewOpacity(0.35f)) ]
				+ SOverlay::Slot().Padding(8.f, 2.f)
				[
					SNew(STextBlock).Text(Key).Font(MenuStyle::Font(13)).ColorAndOpacity(MenuStyle::Text)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 28.f, 0.f)
			[
				SNew(STextBlock).Text(Action).Font(MenuStyle::Font(18, false)).ColorAndOpacity(MenuStyle::Text)
			];
	}
}

void SLobby::Construct(const FArguments& InArgs)
{
	PlayerController = InArgs._PlayerController;
	Travel = InArgs._Travel;
	Build(InArgs._Travel, InArgs._OnLeave, InArgs._OnQuit,
		SNew(SOverlay)
		+ SOverlay::Slot()[ Fill(Wash) ]
		+ SOverlay::Slot().HAlign(HAlign_Left).Padding(117.f, 0.f, 0.f, 0.f)
		[
			SNew(SBox).WidthOverride(700.f)[ MakePanel() ]
		]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, 56.f, 108.f, 0.f)
		[
			SNew(SBox).WidthOverride(640.f)[ MakePlayers() ]
		]);
}

TSharedRef<SWidget> SLobby::MakePanel()
{
	const ASweepSnipeGameState* State = GetState();
	const FString Map = State ? State->GetWorld()->GetOutermost()->GetName() : FString();
	const FPlayableMap* Playable = USweepSnipeSettings::Get().FindMap(Map);
	const FString Code = Travel.IsValid() ? Travel->GetJoinCode() : FString();
	const TAttribute<EVisibility> OnMainPage = TAttribute<EVisibility>::CreateLambda([this]() { return IsOnMainPage() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; });

	const TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f)[ InfoLine(FText::Format(LOCTEXT("MapLine", "Map: {0}"), USweepSnipeTravelSubsystem::GetMapTitle(Map))) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f)
		[
			SNew(STextBlock).Font(MenuStyle::Font(20, false)).ColorAndOpacity(Info)
			.Text_Lambda([this]() { return GetState() ? FText::Format(LOCTEXT("GameLine", "GAME: DUEL TO {0}"), GetState()->GetKillsToWin()) : FText::GetEmpty(); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f)
		[
			SNew(STextBlock).Font(MenuStyle::Font(20, false)).ColorAndOpacity(Info)
			.Text_Lambda([this]() { return FText::Format(LOCTEXT("BotLine", "BOT: {0}"), GetBotText().ToUpper()); })
		];
	if (!Code.IsEmpty())
	{
		Lines->AddSlot().AutoHeight().Padding(0.f, 3.f)[ InfoLine(FText::Format(LOCTEXT("CodeLine", "Join code: {0}"), FText::FromString(Code))) ];
	}

	Lines->AddSlot().AutoHeight().Padding(0.f, 3.f)
	[
		SNew(STextBlock).Font(MenuStyle::Font(20, false)).ColorAndOpacity(MenuStyle::Text).AutoWrapText(true)
		.Visibility_Lambda([this]() { return GetState() && GetState()->GetLastResult().IsSet() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		.Text_Lambda([this]()
		{
			const FDuelResult Result = GetState() ? GetState()->GetLastResult() : FDuelResult();
			return FText::Format(LOCTEXT("LastResult", "Last match: {0} beat {1}, {2} to {3}"), FText::FromString(Result.Winner), FText::FromString(Result.Loser), Result.WinnerKills, Result.LoserKills);
		})
	];

	return SNew(SOverlay)
		+ SOverlay::Slot()[ SNew(SFade).Top(PanelTop).Bottom(PanelBottom) ]
		+ SOverlay::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[ SNew(SFade).Top(Band.CopyWithNewOpacity(0.1f)).Bottom(Band) ]
				+ SOverlay::Slot().Padding(Inset, 60.f, Inset, 8.f)
				[
					SNew(STextBlock).Text_Lambda([this]() { return GetTitle(LOCTEXT("LobbyTitle", "Duel lobby")).ToUpper(); }).Font(MenuStyle::Font(42, false)).ColorAndOpacity(MenuStyle::Text)
				]
			]
			+ SVerticalBox::Slot().AutoHeight()[ Rule() ]
			+ SVerticalBox::Slot().AutoHeight().Padding(Inset, 10.f, Inset, 0.f)
			[
				SNew(SBox).Visibility(OnMainPage)[ Lines ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 24.f, 0.f, 0.f)[ Rule() ]
			+ SVerticalBox::Slot().AutoHeight()[ MakeRows() ]
			+ SVerticalBox::Slot().AutoHeight()[ Rule() ]
			+ SVerticalBox::Slot().AutoHeight().Padding(Inset, 14.f, Inset, 0.f)
			[
				SNew(STextBlock).Font(MenuStyle::Font(18, false)).ColorAndOpacity(Info).AutoWrapText(true)
				.Text_Lambda([this]() { return GetNotice().IsEmpty() && IsOnMainPage() ? GetStatus() : GetNotice(); })
			]
			// Shrinks when the rows above need the room.
			+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 14.f, 0.f, 0.f)
			[
				SNew(SBox).VAlign(VAlign_Bottom)
				[
					SNew(SBox).Visibility(OnMainPage).HeightOverride(210.f)
					[
						SNew(SOverlay)
						+ SOverlay::Slot()[ Fill(Band) ]
						+ SOverlay::Slot().Padding(60.f, 30.f)
						[
							SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
							[
								SNew(SImage).Image(HudStyle::Brush("Rifle")).ColorAndOpacity(Info.CopyWithNewOpacity(0.55f))
							]
						]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(Inset, 16.f)
			[
				SNew(STextBlock).Text(Playable ? Playable->Description : FText::GetEmpty()).Visibility(OnMainPage).Font(MenuStyle::Font(18, false)).ColorAndOpacity(Info)
			]
			+ SVerticalBox::Slot().AutoHeight()[ Rule() ]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[ Fill(Band) ]
				+ SOverlay::Slot().Padding(Inset, 18.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[ KeyHint(LOCTEXT("EnterKey", "Enter"), LOCTEXT("SelectHint", "Select")) ]
					+ SHorizontalBox::Slot().AutoWidth()[ KeyHint(LOCTEXT("ArrowKeys", "Up / Down"), LOCTEXT("MoveHint", "Move")) ]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SBox).Visibility_Lambda([this]() { return IsOnMainPage() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
						[
							KeyHint(LOCTEXT("EscapeKey", "Esc"), LOCTEXT("Back", "Back"))
						]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight()[ Rule() ]
			+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).HeightOverride(40.f) ]
		];
}

TSharedRef<SWidget> SLobby::MakePlayers() const
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(STextBlock).Font(MenuStyle::Font(20, false)).ColorAndOpacity(MenuStyle::Text)
			.Text_Lambda([this]()
			{
				const int32 Count = (GetPlayer(0) ? 1 : 0) + (GetPlayer(1) ? 1 : 0);
				return FText::Format(LOCTEXT("PlayerCount", "{0} {0}|plural(one=Player,other=Players) (2 max)"), Count);
			})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f)[ MakePlayerRow(0) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f)[ MakePlayerRow(1) ];
}

TSharedRef<SWidget> SLobby::MakePlayerRow(int32 Slot) const
{
	return SNew(SBox).HeightOverride(50.f)
		[
			SNew(SHorizontalBox)
			// Lit once they're ready.
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
			[
				SNew(SBox).WidthOverride(18.f).HeightOverride(18.f)
				[
					SNew(SImage).Image(HudStyle::Brush("Disc"))
					.ColorAndOpacity_Lambda([this, Slot]()
					{
						const ASweepSnipePlayerState* Player = GetPlayer(Slot);
						return FSlateColor(!Player ? FLinearColor::Transparent : Player->IsReady() ? HudStyle::Good : Info.CopyWithNewOpacity(0.35f));
					})
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SImage).Image(MenuStyle::White())
					.ColorAndOpacity_Lambda([this, Slot]()
					{
						// The colours they have in the match.
						const ASweepSnipePlayerState* Player = GetPlayer(Slot);
						return FSlateColor(!Player ? Band.CopyWithNewOpacity(0.5f) : Player == GetMine() ? HudStyle::OwnRow : HudStyle::FoeRow);
					})
				]
				+ SOverlay::Slot()[ SNew(SFade).Top(FLinearColor(1.f, 1.f, 1.f, 0.1f)).Bottom(FLinearColor(0.f, 0.f, 0.f, 0.25f)) ]
				+ SOverlay::Slot().VAlign(VAlign_Center).Padding(16.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(MenuStyle::Font(20, false)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.Text_Lambda([this, Slot]()
						{
							const ASweepSnipePlayerState* Player = GetPlayer(Slot);
							return Player ? FText::FromString(Player->GetPlayerName()) : LOCTEXT("OpenSlot", "Open");
						})
						.ColorAndOpacity_Lambda([this, Slot]() { return FSlateColor(GetPlayer(Slot) ? FLinearColor::White : Info); })
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
					[
						SNew(SImage).Image(HudStyle::Brush("Speaker"))
						.Visibility_Lambda([this, Slot]()
						{
							const ASweepSnipePlayerState* Player = GetPlayer(Slot);
							return Player && PlayerController->IsTalking(*Player) ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
						})
					]
					// Of its own, so a long name can't push it out.
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
					[
						SNew(STextBlock).Font(MenuStyle::Font(14, false)).ColorAndOpacity(MenuStyle::Text)
						.Text_Lambda([this, Slot]()
						{
							const ASweepSnipePlayerState* Player = GetPlayer(Slot);
							if (!Player)
							{
								return FText::GetEmpty();
							}
							if (Player == GetMine())
							{
								return Player->IsHost() ? LOCTEXT("YouHost", "you, host") : LOCTEXT("You", "you");
							}
							return Player->IsABot() ? LOCTEXT("Bot", "bot") : Player->IsHost() ? LOCTEXT("Host", "host") : FText::GetEmpty();
						})
					]
				]
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(130.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[ Fill(Band) ]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(MenuStyle::Font(14))
						.Text_Lambda([this, Slot]()
						{
							const ASweepSnipePlayerState* Player = GetPlayer(Slot);
							return !Player ? FText::GetEmpty() : Player->IsReady() ? LOCTEXT("IsReady", "READY") : LOCTEXT("NotReady", "NOT READY");
						})
						.ColorAndOpacity_Lambda([this, Slot]()
						{
							const ASweepSnipePlayerState* Player = GetPlayer(Slot);
							return FSlateColor(Player && Player->IsReady() ? HudStyle::Good : Info);
						})
					]
				]
			]
		];
}

TSharedRef<SMenuButton> SLobby::MakeButton(const TAttribute<FText>& Label, const TAttribute<FText>& Detail, FSimpleDelegate OnClicked) const
{
	return SNew(SMenuButton).Label(Label).Detail(Detail).Filled(true).OnClicked(OnClicked);
}

void SLobby::AddMainRows()
{
	AddButton(
		TAttribute<FText>::CreateSPLambda(this, [this]() { return GetMine() && GetMine()->IsReady() ? LOCTEXT("CancelReady", "CANCEL READY") : LOCTEXT("ReadyUp", "READY UP"); }),
		FText::GetEmpty(),
		FSimpleDelegate::CreateSPLambda(this, [this]()
		{
			if (PlayerController.IsValid() && GetMine())
			{
				PlayerController->Server_SetReady(!GetMine()->IsReady());
			}
		}));
	const TAttribute<EVisibility> ForHost = TAttribute<EVisibility>::CreateSPLambda(this, [this]() { return GetMine() && GetMine()->IsHost() ? EVisibility::Visible : EVisibility::Collapsed; });
	AddButton(LOCTEXT("ChangeMap", "Change map"), FText::GetEmpty(), FSimpleDelegate::CreateSP(this, &SLobby::ShowMaps))->SetVisibility(ForHost);
	AddButton(TAttribute<FText>::CreateSPLambda(this, [this]() { return FText::Format(LOCTEXT("ChangeBot", "Bot: {0}"), GetBotText()); }), FText::GetEmpty(),
		FSimpleDelegate::CreateSP(this, &SLobby::ChangeBot))->SetVisibility(ForHost);
}

FText SLobby::GetBotText() const
{
	const ASweepSnipeGameState* State = GetState();
	if (!State || State->GetBots() == 0)
	{
		return LOCTEXT("NoBot", "None");
	}
	switch (State->GetBotDifficulty())
	{
	case EBotDifficulty::Easy: return LOCTEXT("Easy", "Easy");
	case EBotDifficulty::Hard: return LOCTEXT("Hard", "Hard");
	default: return LOCTEXT("Normal", "Normal");
	}
}

void SLobby::ShowMaps()
{
	ShowPage(LOCTEXT("ChangeMap", "Change map"), [this]()
	{
		const FPlayableMap* Current = GetState() ? USweepSnipeSettings::Get().FindMap(GetState()->GetWorld()->GetOutermost()->GetName()) : nullptr;
		for (const FPlayableMap& Map : USweepSnipeSettings::Get().Maps)
		{
			AddButton(Map.DisplayName, &Map == Current ? LOCTEXT("CurrentMap", "You're here") : Map.Description, FSimpleDelegate::CreateSPLambda(this, [this, Path = Map.Map.GetLongPackageName()]()
			{
				if (PlayerController.IsValid())
				{
					PlayerController->Server_ChangeMap(Path); // Nothing happens for the current one.
				}
				ShowMain();
			}));
		}
	});
}

void SLobby::ChangeBot()
{
	const ASweepSnipeGameState* State = GetState();
	if (!State || !PlayerController.IsValid())
	{
		return;
	}
	const bool bBot = State->GetBots() == 0 || State->GetBotDifficulty() != EBotDifficulty::Hard;
	const EBotDifficulty Next = State->GetBots() == 0 || !bBot ? EBotDifficulty::Easy : EBotDifficulty(int32(State->GetBotDifficulty()) + 1);
	PlayerController->Server_SetBot(bBot, Next);
}

const ASweepSnipeGameState* SLobby::GetState() const
{
	const UWorld* World = PlayerController.IsValid() ? PlayerController->GetWorld() : nullptr;
	return World ? World->GetGameState<ASweepSnipeGameState>() : nullptr;
}

const ASweepSnipePlayerState* SLobby::GetPlayer(int32 Slot) const
{
	if (const ASweepSnipeGameState* State = GetState())
	{
		for (const APlayerState* Player : State->PlayerArray)
		{
			const ASweepSnipePlayerState* Duelist = Cast<ASweepSnipePlayerState>(Player);
			if (Duelist && Duelist->GetDuelSlot() == Slot)
			{
				return Duelist;
			}
		}
	}
	return nullptr;
}

const ASweepSnipePlayerState* SLobby::GetMine() const
{
	return PlayerController.IsValid() ? PlayerController->GetPlayerState<ASweepSnipePlayerState>() : nullptr;
}

FText SLobby::GetStatus() const
{
	const ASweepSnipePlayerState* Mine = GetMine();
	const ASweepSnipePlayerState* Other = GetPlayer(0) == Mine ? GetPlayer(1) : GetPlayer(0);
	if (!Other)
	{
		return LOCTEXT("WaitingForOpponent", "Waiting for an opponent to join");
	}
	const bool bReady = Mine && Mine->IsReady();
	const float Left = GetState()->GetPhaseTimeLeft();
	if (Left > 0.f)
	{
		return FText::Format(bReady ? LOCTEXT("TheyHave", "{0} has {1} s to get ready") : LOCTEXT("YouHave", "{0} is ready. Get ready within {1} s, or you'll be removed"),
			FText::FromString(Other->GetPlayerName()), FMath::CeilToInt(Left));
	}
	return bReady
		? FText::Format(LOCTEXT("WaitingForThem", "Waiting for {0}"), FText::FromString(Other->GetPlayerName()))
		: LOCTEXT("StartsWhenReady", "The match starts once you're both ready");
}

#undef LOCTEXT_NAMESPACE

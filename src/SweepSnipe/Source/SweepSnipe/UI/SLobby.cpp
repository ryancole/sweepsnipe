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
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SweepSnipeMenu"

using namespace SweepSnipe;

namespace
{
	/** Dark at the sides, behind the text, and clear in the middle, where the map shows. */
	class SSideFade : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSideFade) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs) { SetVisibility(EVisibility::HitTestInvisible); }

		virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override { return FVector2D::ZeroVector; }

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
			FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override
		{
			const FVector2f Size(Geometry.GetLocalSize());
			const FLinearColor Color = MenuStyle::Background * WidgetStyle.GetColorAndOpacityTint();
			// Stops across a vertical line run along the box. The text at each side is 540 wide with its margin.
			const float ClearFrom = 0.53f * Size.X;
			const float ClearTo = 0.57f * Size.X;
			FSlateDrawElement::MakeGradient(Out, LayerId, Geometry.ToPaintGeometry(),
				{
					FSlateGradientStop(FVector2f::ZeroVector, Color.CopyWithNewOpacity(0.94f * Color.A)),
					FSlateGradientStop(FVector2f(FMath::Min(540.f, ClearFrom), 0.f), Color.CopyWithNewOpacity(0.9f * Color.A)),
					FSlateGradientStop(FVector2f(ClearFrom, 0.f), Color.CopyWithNewOpacity(0.2f * Color.A)),
					FSlateGradientStop(FVector2f(ClearTo, 0.f), Color.CopyWithNewOpacity(0.2f * Color.A)),
					FSlateGradientStop(FVector2f(FMath::Max(Size.X - 540.f, ClearTo), 0.f), Color.CopyWithNewOpacity(0.72f * Color.A)),
					FSlateGradientStop(FVector2f(Size.X, 0.f), Color.CopyWithNewOpacity(0.85f * Color.A)),
				}, Orient_Vertical);
			return LayerId;
		}
	};
}

void SLobby::Construct(const FArguments& InArgs)
{
	PlayerController = InArgs._PlayerController;
	Build(InArgs._Travel, InArgs._OnLeave, InArgs._OnQuit,
		SNew(SOverlay)
		+ SOverlay::Slot()[ SNew(SSideFade) ]
		+ SOverlay::Slot().VAlign(VAlign_Center).Padding(80.f, 0.f)
		[
			// One row, so the players stay level with the title as the menu under it changes height.
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(460.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(LOCTEXT("LobbyTitle", "DUEL LOBBY")).Font(MenuStyle::Font(52)).ColorAndOpacity(MenuStyle::Text)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 26.f)
					[
						SNew(STextBlock).Text_Lambda([this]() { return GetTitle(GetMatchText()); }).Font(MenuStyle::Font(16, false)).ColorAndOpacity(MenuStyle::Accent)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(20.f, 0.f, 0.f, 16.f)
					[
						MakeStatus()
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						MakeRows()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 22.f, 0.f, 0.f)
					[
						SNew(STextBlock).Text_Lambda([this]() { return GetNotice(); }).Font(MenuStyle::Font(14, false)).ColorAndOpacity(MenuStyle::Text).AutoWrapText(true)
					]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(40.f, 16.f, 0.f, 0.f) // The title has room above its letters.
			[
				SNew(SBox).WidthOverride(460.f)[ MakePlayers() ]
			]
		]);
}

TSharedRef<SWidget> SLobby::MakePlayers() const
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[ MenuStyle::Section(LOCTEXT("PlayersSection", "PLAYERS")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)[ MakePlayerRow(0) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)[ MakePlayerRow(1) ];
}

TSharedRef<SWidget> SLobby::MakeStatus() const
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Text(this, &SLobby::GetStatus).Font(MenuStyle::Font(14, false)).ColorAndOpacity(MenuStyle::Text).AutoWrapText(true)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
		[
			SNew(STextBlock).Font(MenuStyle::Font(14, false)).ColorAndOpacity(MenuStyle::Dim).AutoWrapText(true)
			.Visibility_Lambda([this]() { return GetState() && GetState()->GetLastResult().IsSet() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			.Text_Lambda([this]()
			{
				const FDuelResult Result = GetState() ? GetState()->GetLastResult() : FDuelResult();
				return FText::Format(LOCTEXT("LastResult", "Last match: {0} beat {1}, {2} to {3}"), FText::FromString(Result.Winner), FText::FromString(Result.Loser), Result.WinnerKills, Result.LoserKills);
			})
		];
}

TSharedRef<SWidget> SLobby::MakePlayerRow(int32 Slot) const
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Font(MenuStyle::Font(16)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			.Text_Lambda([this, Slot]()
			{
				const ASweepSnipePlayerState* Player = GetPlayer(Slot);
				return Player ? FText::FromString(Player->GetPlayerName()) : LOCTEXT("OpenSlot", "Open");
			})
			.ColorAndOpacity_Lambda([this, Slot]() { return FSlateColor(GetPlayer(Slot) ? MenuStyle::Text : MenuStyle::Dim); })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
		[
			SNew(SImage).Image(HudStyle::Brush("Speaker")).ColorAndOpacity(MenuStyle::Accent)
			// Hidden rather than collapsed, so the row keeps its height.
			.Visibility_Lambda([this, Slot]()
			{
				const ASweepSnipePlayerState* Player = GetPlayer(Slot);
				return Player && PlayerController.IsValid() && PlayerController->IsTalking(*Player) ? EVisibility::HitTestInvisible : EVisibility::Hidden;
			})
		]
		// Of its own, so a long name can't push it out.
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
		[
			SNew(STextBlock).Font(MenuStyle::Font(12, false)).ColorAndOpacity(MenuStyle::Dim)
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
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).MinDesiredWidth(110.f).HAlign(HAlign_Right)
			[
				SNew(STextBlock).Font(MenuStyle::Font(16))
				.Text_Lambda([this, Slot]()
				{
					const ASweepSnipePlayerState* Player = GetPlayer(Slot);
					return !Player ? FText::GetEmpty() : Player->IsReady() ? LOCTEXT("IsReady", "Ready") : LOCTEXT("NotReady", "Not ready");
				})
				.ColorAndOpacity_Lambda([this, Slot]()
				{
					const ASweepSnipePlayerState* Player = GetPlayer(Slot);
					return FSlateColor(Player && Player->IsReady() ? MenuStyle::Accent : MenuStyle::Dim);
				})
			]
		];
}

void SLobby::AddMainRows()
{
	AddButton(
		TAttribute<FText>::CreateSPLambda(this, [this]() { return GetMine() && GetMine()->IsReady() ? LOCTEXT("CancelReady", "Cancel ready") : LOCTEXT("ReadyUp", "Ready up"); }),
		FText::GetEmpty(),
		FSimpleDelegate::CreateSPLambda(this, [this]()
		{
			if (PlayerController.IsValid() && GetMine())
			{
				PlayerController->Server_SetReady(!GetMine()->IsReady());
			}
		}));
	const TAttribute<EVisibility> ForHost = TAttribute<EVisibility>::CreateSPLambda(this, [this]() { return GetMine() && GetMine()->IsHost() ? EVisibility::Visible : EVisibility::Collapsed; });
	AddSection(LOCTEXT("SettingsSection", "MATCH SETTINGS"))->SetVisibility(ForHost);
	AddSetting(LOCTEXT("MapSetting", "Map"), GetState() ? USweepSnipeTravelSubsystem::GetMapTitle(GetState()->GetWorld()->GetOutermost()->GetName()) : FText::GetEmpty(),
		FSimpleDelegate::CreateSP(this, &SLobby::ShowMaps))->SetVisibility(ForHost);
	AddSetting(LOCTEXT("BotSetting", "Bot"), TAttribute<FText>::CreateSP(this, &SLobby::GetBotText), FSimpleDelegate::CreateSP(this, &SLobby::ChangeBot))->SetVisibility(ForHost);
	AddSpace()->SetVisibility(ForHost);
}

FText SLobby::GetMatchText() const
{
	const ASweepSnipeGameState* State = GetState();
	if (!State)
	{
		return FText::GetEmpty();
	}
	const FText Match = FText::Format(LOCTEXT("LobbyMatch", "{0}, duel to {1}"), USweepSnipeTravelSubsystem::GetMapTitle(State->GetWorld()->GetOutermost()->GetName()), State->GetKillsToWin());
	const FString Code = Travel.IsValid() ? Travel->GetJoinCode() : FString();
	return Code.IsEmpty() ? Match : FText::Format(LOCTEXT("LobbyMatchCode", "{0}. Join code {1}"), Match, FText::FromString(Code));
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

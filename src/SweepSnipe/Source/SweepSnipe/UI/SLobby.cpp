// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SLobby.h"
#include "Engine/World.h"
#include "Game/SweepSnipeGameState.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "Player/SweepSnipePlayerController.h"
#include "UI/MenuStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SweepSnipeMenu"

using namespace SweepSnipe;

void SLobby::Construct(const FArguments& InArgs)
{
	PlayerController = InArgs._PlayerController;
	const TSharedRef<SWidget> Header = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 20.f)
		[
			SNew(STextBlock).Text(this, &SLobby::GetMatchText).Font(MenuStyle::Font(18)).ColorAndOpacity(MenuStyle::Text)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(20.f, 0.f, 0.f, 6.f)
		[
			MenuStyle::Section(LOCTEXT("PlayersSection", "PLAYERS"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(20.f, 4.f, 0.f, 4.f)
		[
			MakePlayerRow(0)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(20.f, 4.f, 0.f, 26.f)
		[
			MakePlayerRow(1)
		];
	Build(InArgs._Travel, LOCTEXT("LobbyTitle", "Lobby"), 0.85f, Header, InArgs._OnLeave, InArgs._OnQuit);
}

TSharedRef<SWidget> SLobby::MakePlayerRow(int32 Slot) const
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Font(MenuStyle::Font(18)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			.Text_Lambda([this, Slot]()
			{
				const ASweepSnipePlayerState* Player = GetPlayer(Slot);
				if (!Player)
				{
					return LOCTEXT("OpenSlot", "Open");
				}
				return FText::FromString(Player->GetPlayerName());
			})
			.ColorAndOpacity_Lambda([this, Slot]() { return FSlateColor(GetPlayer(Slot) ? MenuStyle::Text : MenuStyle::Dim); })
		]
		// Of its own, so a long name can't push it out.
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
		[
			SNew(STextBlock).Font(MenuStyle::Font(14, false)).ColorAndOpacity(MenuStyle::Dim)
			.Text_Lambda([this, Slot]()
			{
				const ASweepSnipePlayerState* Player = GetPlayer(Slot);
				return !Player ? FText::GetEmpty() : Player == GetMine() ? LOCTEXT("You", "you") : Player->IsABot() ? LOCTEXT("Bot", "bot") : FText::GetEmpty();
			})
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16.f, 0.f, 0.f, 0.f)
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
				return FSlateColor(Player && Player->IsReady() ? MenuStyle::Accent : MenuStyle::Dim);
			})
		];
}

void SLobby::AddMainRows()
{
	AddButton(
		TAttribute<FText>::CreateSPLambda(this, [this]() { return GetMine() && GetMine()->IsReady() ? LOCTEXT("CancelReady", "Not ready") : LOCTEXT("ReadyUp", "Ready"); }),
		TAttribute<FText>::CreateSP(this, &SLobby::GetStatus),
		FSimpleDelegate::CreateSPLambda(this, [this]()
		{
			if (PlayerController.IsValid() && GetMine())
			{
				PlayerController->Server_SetReady(!GetMine()->IsReady());
			}
		}));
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

FText SLobby::GetMatchText() const
{
	const ASweepSnipeGameState* State = GetState();
	return State ? FText::Format(LOCTEXT("LobbyMatch", "{0}, duel to {1}"), USweepSnipeTravelSubsystem::GetMapTitle(State->GetWorld()->GetOutermost()->GetName()), State->GetKillsToWin()) : FText::GetEmpty();
}

FText SLobby::GetStatus() const
{
	const ASweepSnipePlayerState* Mine = GetMine();
	const ASweepSnipePlayerState* Other = GetPlayer(0) == Mine ? GetPlayer(1) : GetPlayer(0);
	if (!Other)
	{
		return LOCTEXT("WaitingForOpponent", "Waiting for an opponent to join");
	}
	return Mine && Mine->IsReady()
		? FText::Format(LOCTEXT("WaitingForThem", "Waiting for {0}"), FText::FromString(Other->GetPlayerName()))
		: LOCTEXT("StartsWhenReady", "The match starts once you're both ready");
}

#undef LOCTEXT_NAMESPACE

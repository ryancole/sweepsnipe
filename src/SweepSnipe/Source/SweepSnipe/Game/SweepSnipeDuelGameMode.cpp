// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeDuelGameMode.h"
#include "Combat/VitalsComponent.h"
#include "EngineUtils.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerStart.h"
#include "Player/SweepSnipeCharacter.h"
#include "Settings/SweepSnipeSettings.h"
#include "Weapons/GrenadePickup.h"
#include "Weapons/StickyGrenade.h"

using namespace SweepSnipe;

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeDuel, Log, All);

namespace
{
	const TCHAR* PhaseName(EDuelPhase Phase)
	{
		switch (Phase)
		{
		case EDuelPhase::WaitingForPlayers: return TEXT("WaitingForPlayers");
		case EDuelPhase::Countdown: return TEXT("Countdown");
		case EDuelPhase::Playing: return TEXT("Playing");
		case EDuelPhase::RoundOver: return TEXT("RoundOver");
		case EDuelPhase::MatchOver: return TEXT("MatchOver");
		default: return TEXT("?");
		}
	}

	FDuelParams ParamsFromSettings()
	{
		const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
		FDuelParams Params;
		Params.KillsToWin = Settings.DuelKillsToWin;
		Params.CountdownSeconds = Settings.DuelCountdownSeconds;
		Params.RoundOverSeconds = Settings.DuelRoundOverSeconds;
		Params.MatchOverSeconds = Settings.DuelMatchOverSeconds;
		return Params;
	}
}

void ASweepSnipeDuelGameMode::InitGameState()
{
	Super::InitGameState();
	Rules = FDuelRules(ParamsFromSettings());
	PublishState();
}

int32 ASweepSnipeDuelGameMode::SlotOf(const AController* Controller)
{
	const ASweepSnipePlayerState* State = Controller ? Controller->GetPlayerState<ASweepSnipePlayerState>() : nullptr;
	return State ? State->GetDuelSlot() : INDEX_NONE;
}

TArray<AController*> ASweepSnipeDuelGameMode::GetDuelists() const
{
	TArray<AController*> Duelists = GetPlayers();
	Duelists.RemoveAll([](const AController* Player) { return SlotOf(Player) == INDEX_NONE; });
	return Duelists;
}

void ASweepSnipeDuelGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	// A bot gives up its place.
	const int32 Humans = GetDuelists().FilterByPredicate([](const AController* Player) { return !Player->PlayerState->IsABot(); }).Num();
	if (ErrorMessage.IsEmpty() && Humans >= 2)
	{
		ErrorMessage = TEXT("This duel already has two players.");
	}
}

void ASweepSnipeDuelGameMode::OnPlayerJoining(AController& Player)
{
	// The slot picks the spawn, so it's set before the pawn spawns.
	if (ASweepSnipePlayerState* State = Player.GetPlayerState<ASweepSnipePlayerState>())
	{
		const bool bFirstTaken = GetDuelists().ContainsByPredicate([](const AController* Duelist) { return SlotOf(Duelist) == 0; });
		State->SetDuelSlot(bFirstTaken ? 1 : 0);
		UE_LOG(LogSweepSnipeDuel, Log, TEXT("%s joined as slot %d"), *State->GetPlayerName(), State->GetDuelSlot());
		State->ResetScores();
	}
}

void ASweepSnipeDuelGameMode::OnPlayerJoined(AController& Player)
{
	if (Rules.SetPlayerCount(GetDuelists().Num()))
	{
		ResetScores();
		RespawnDuelists();
	}
	PublishState();
}

void ASweepSnipeDuelGameMode::Logout(AController* Exiting)
{
	if (ASweepSnipePlayerState* State = Exiting ? Exiting->GetPlayerState<ASweepSnipePlayerState>() : nullptr)
	{
		State->SetDuelSlot(INDEX_NONE);
	}
	Super::Logout(Exiting);

	Rules.SetPlayerCount(GetDuelists().Num());
	ResetScores(); // That ended the match.
	LastScorerSlot = INDEX_NONE;
	PublishState();
}

AActor* ASweepSnipeDuelGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	const int32 Slot = SlotOf(Player);
	if (Slot != INDEX_NONE)
	{
		const FName Tag(*FString::Printf(TEXT("Slot%d"), Slot));
		for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
		{
			if (It->PlayerStartTag == Tag)
			{
				return *It;
			}
		}
	}
	return Super::ChoosePlayerStart_Implementation(Player);
}

void ASweepSnipeDuelGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const EDuelPhase Before = Rules.GetPhase();
	if (Rules.Tick(DeltaSeconds))
	{
		if (Before == EDuelPhase::MatchOver)
		{
			ResetScores();
		}
		RespawnDuelists();
	}
	if (Rules.GetPhase() != Before)
	{
		PublishState();
	}
}

void ASweepSnipeDuelGameMode::OnPlayerKilled(ASweepSnipeCharacter* Victim, AController* Killer)
{
	if (Rules.GetPhase() == EDuelPhase::WaitingForPlayers)
	{
		if (Victim)
		{
			RespawnAfterDelay(*Victim); // Warm-up: nothing counts.
		}
		return;
	}

	const AController* VictimController = Victim ? Victim->GetController() : nullptr;
	const int32 VictimSlot = SlotOf(VictimController);
	const int32 KillerSlot = Killer && Killer != VictimController ? SlotOf(Killer) : INDEX_NONE;
	const bool bAnswer = Victim && Victim->GetVitals()->GetDeathBlow().bAnswer;
	if (Rules.OnKill(KillerSlot, VictimSlot, bAnswer))
	{
		LastScorerSlot = bAnswer ? BothSlots : KillerSlot;
		CountKill(*Victim, KillerSlot != INDEX_NONE ? Killer : nullptr);
		UE_LOG(LogSweepSnipeDuel, Log, TEXT("Slot %d killed slot %d: %d - %d"), KillerSlot, VictimSlot, Rules.GetScore(0), Rules.GetScore(1));
		PublishState();
	}
	// Outside play (a bullet still flying after the round ended) a death changes nothing; the next round respawns them.
}

void ASweepSnipeDuelGameMode::RespawnDuelists()
{
	// Every round starts with the same grenades: none lying armed, every pickup in place.
	AStickyGrenade::RemoveAll(*GetWorld());
	AGrenadePickup::RestoreAll(*GetWorld());

	for (AController* Controller : GetDuelists())
	{
		if (APawn* Pawn = Controller->GetPawn())
		{
			Controller->UnPossess();
			Pawn->Destroy();
		}
		RestartPlayer(Controller);
	}
}

void ASweepSnipeDuelGameMode::PublishState()
{
	UE_LOG(LogSweepSnipeDuel, Log, TEXT("Phase %s, score %d - %d"), PhaseName(Rules.GetPhase()), Rules.GetScore(0), Rules.GetScore(1));
	for (const AController* Duelist : GetDuelists())
	{
		Duelist->PlayerState->SetScore(float(Rules.GetScore(SlotOf(Duelist))));
	}
	if (ASweepSnipeGameState* State = GetGameState<ASweepSnipeGameState>())
	{
		State->SetDuelState(Rules, LastScorerSlot);
	}
}

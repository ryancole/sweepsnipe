// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeDuelGameMode.h"
#include "Combat/VitalsComponent.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerStart.h"
#include "Player/SweepSnipeCharacter.h"
#include "Settings/SweepSnipeMatchSettings.h"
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
		case EDuelPhase::MatchOver: return TEXT("MatchOver");
		default: return TEXT("?");
		}
	}

	FDuelParams ParamsFromSettings()
	{
		const USweepSnipeMatchSettings& Settings = USweepSnipeMatchSettings::Get();
		FDuelParams Params;
		Params.KillsToWin = Settings.DuelKillsToWin;
		Params.CountdownSeconds = Settings.DuelCountdownSeconds;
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
	// The slot picks the end they start at, so it's set before the pawn spawns.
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
		StartDuelists();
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
	for (const AController* Duelist : GetDuelists())
	{
		ASweepSnipeCharacter* Character = Cast<ASweepSnipeCharacter>(Duelist->GetPawn());
		if (Character && Character->GetVitals()->IsDead())
		{
			RespawnAfterDelay(*Character); // The result may have kept them dead.
		}
	}
	PublishState();
}

bool ASweepSnipeDuelGameMode::IsStartFor(const APlayerStart& Start, const AController& Player) const
{
	const int32 Slot = SlotOf(&Player);
	return Slot == INDEX_NONE || Start.PlayerStartTag == FName(*FString::Printf(TEXT("Slot%d"), Slot));
}

bool ASweepSnipeDuelGameMode::MayRespawn() const
{
	return Rules.GetPhase() != EDuelPhase::MatchOver;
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
		StartDuelists();
	}
	if (Rules.GetPhase() != Before)
	{
		PublishState();
	}
}

void ASweepSnipeDuelGameMode::OnPlayerKilled(ASweepSnipeCharacter* Victim, AController* Killer)
{
	if (!Victim)
	{
		return;
	}
	RecordDeath(*Victim);
	RespawnAfterDelay(*Victim);

	const AController* VictimController = Victim->GetController();
	const int32 VictimSlot = SlotOf(VictimController);
	const int32 KillerSlot = Killer && Killer != VictimController ? SlotOf(Killer) : INDEX_NONE;
	const bool bAnswer = Victim->GetVitals()->GetDeathBlow().bAnswer;
	if (Rules.OnKill(KillerSlot, VictimSlot, bAnswer))
	{
		CountKill(*Victim, KillerSlot != INDEX_NONE ? Killer : nullptr);
		UE_LOG(LogSweepSnipeDuel, Log, TEXT("Slot %d killed slot %d: %d - %d"), KillerSlot, VictimSlot, Rules.GetScore(0), Rules.GetScore(1));
		PublishState();
	}
	// Outside play (warm-up, or a bullet still flying after the match ended) nothing counts.
}

void ASweepSnipeDuelGameMode::StartDuelists()
{
	// Every match starts with the same grenades: none lying armed, every pickup in place.
	AStickyGrenade::RemoveAll(*GetWorld());
	AGrenadePickup::RestoreAll(*GetWorld());

	// Everyone goes before anyone comes back, so nobody stands on another's start.
	for (AController* Controller : GetDuelists())
	{
		if (APawn* Pawn = Controller->GetPawn())
		{
			Controller->UnPossess();
			Pawn->Destroy();
		}
	}
	StartOver();
	for (AController* Controller : GetDuelists())
	{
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
		State->SetDuelState({ Rules.GetPhase(), Rules.GetPhaseTimeLeft(), Rules.GetParams().KillsToWin, Rules.GetWinner() });
	}
}

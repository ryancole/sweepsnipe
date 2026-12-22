// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeDuelGameMode.h"
#include "EngineUtils.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/PlayerController.h"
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

ASweepSnipeDuelGameMode::ASweepSnipeDuelGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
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

int32 ASweepSnipeDuelGameMode::CountDuelists() const
{
	int32 Count = 0;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		Count += SlotOf(It->Get()) != INDEX_NONE ? 1 : 0;
	}
	return Count;
}

void ASweepSnipeDuelGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (ErrorMessage.IsEmpty() && CountDuelists() >= 2)
	{
		ErrorMessage = TEXT("This duel already has two players.");
	}
}

void ASweepSnipeDuelGameMode::PostLogin(APlayerController* NewPlayer)
{
	// The slot picks the spawn, so it's set before Super spawns the pawn.
	if (ASweepSnipePlayerState* State = NewPlayer ? NewPlayer->GetPlayerState<ASweepSnipePlayerState>() : nullptr)
	{
		bool bTaken[2] = { false, false };
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			const int32 Slot = SlotOf(It->Get());
			if (Slot == 0 || Slot == 1)
			{
				bTaken[Slot] = true;
			}
		}
		State->SetDuelSlot(bTaken[0] ? 1 : 0);
		UE_LOG(LogSweepSnipeDuel, Log, TEXT("%s joined as slot %d"), *State->GetPlayerName(), State->GetDuelSlot());
		State->SetScore(0.f);
	}

	Super::PostLogin(NewPlayer);

	if (Rules.SetPlayerCount(CountDuelists()))
	{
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

	Rules.SetPlayerCount(CountDuelists());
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
		Super::OnPlayerKilled(Victim, Killer); // Warm-up: just respawn.
		return;
	}

	const AController* VictimController = Victim ? Victim->GetController() : nullptr;
	const int32 VictimSlot = SlotOf(VictimController);
	const int32 KillerSlot = Killer && Killer != VictimController ? SlotOf(Killer) : INDEX_NONE;
	if (Rules.OnKill(KillerSlot, VictimSlot))
	{
		LastScorerSlot = KillerSlot;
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

	TArray<APlayerController*> Duelists;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (SlotOf(It->Get()) != INDEX_NONE)
		{
			Duelists.Add(It->Get());
		}
	}
	for (APlayerController* Controller : Duelists)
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
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const int32 Slot = SlotOf(It->Get());
		if (Slot != INDEX_NONE)
		{
			It->Get()->PlayerState->SetScore(float(Rules.GetScore(Slot)));
		}
	}
	if (ASweepSnipeGameState* State = GetGameState<ASweepSnipeGameState>())
	{
		State->SetDuelState(Rules, LastScorerSlot);
	}
}

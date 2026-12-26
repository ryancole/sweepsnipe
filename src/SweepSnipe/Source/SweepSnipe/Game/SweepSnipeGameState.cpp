// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeGameState.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

using namespace SweepSnipe;

void ASweepSnipeGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ASweepSnipeGameState, bIsDuel);
	DOREPLIFETIME(ASweepSnipeGameState, DuelPhase);
	DOREPLIFETIME(ASweepSnipeGameState, PhaseEndServerTime);
	DOREPLIFETIME(ASweepSnipeGameState, MatchStartServerTime);
	DOREPLIFETIME(ASweepSnipeGameState, MatchEndServerTime);
	DOREPLIFETIME(ASweepSnipeGameState, KillsToWin);
	DOREPLIFETIME(ASweepSnipeGameState, WinnerSlot);
	DOREPLIFETIME(ASweepSnipeGameState, LastScorerSlot);
}

bool ASweepSnipeGameState::IsCombatAllowed() const
{
	const EDuelPhase Phase = GetDuelPhase();
	return Phase == EDuelPhase::Playing || Phase == EDuelPhase::WaitingForPlayers;
}

bool ASweepSnipeGameState::IsCombatAllowed(const UWorld* World)
{
	const ASweepSnipeGameState* State = World ? World->GetGameState<ASweepSnipeGameState>() : nullptr;
	return !State || State->IsCombatAllowed();
}

float ASweepSnipeGameState::GetPhaseTimeLeft() const
{
	return FMath::Max(0.f, float(PhaseEndServerTime - GetServerWorldTimeSeconds()));
}

float ASweepSnipeGameState::GetMatchSeconds() const
{
	const EDuelPhase Phase = GetDuelPhase();
	if (!bIsDuel || Phase == EDuelPhase::WaitingForPlayers)
	{
		return 0.f;
	}
	const double Now = Phase == EDuelPhase::MatchOver ? MatchEndServerTime : GetServerWorldTimeSeconds();
	return FMath::Max(0.f, float(Now - MatchStartServerTime));
}

void ASweepSnipeGameState::SetDuelState(const FDuelRules& Rules, int32 InLastScorerSlot)
{
	const EDuelPhase OldPhase = GetDuelPhase();
	const EDuelPhase NewPhase = Rules.GetPhase();
	bIsDuel = true;
	DuelPhase = uint8(NewPhase);
	PhaseEndServerTime = GetServerWorldTimeSeconds() + Rules.GetPhaseTimeLeft();
	if (NewPhase == EDuelPhase::Countdown && (OldPhase == EDuelPhase::WaitingForPlayers || OldPhase == EDuelPhase::MatchOver))
	{
		MatchStartServerTime = PhaseEndServerTime;
	}
	if (NewPhase == EDuelPhase::MatchOver && OldPhase != EDuelPhase::MatchOver)
	{
		MatchEndServerTime = GetServerWorldTimeSeconds();
	}
	KillsToWin = Rules.GetParams().KillsToWin;
	WinnerSlot = int8(Rules.GetWinner());
	LastScorerSlot = int8(InLastScorerSlot);
}

void ASweepSnipePlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ASweepSnipePlayerState, DuelSlot);
}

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

void ASweepSnipeGameState::SetDuelState(const FDuelRules& Rules, int32 InLastScorerSlot)
{
	bIsDuel = true;
	DuelPhase = uint8(Rules.GetPhase());
	PhaseEndServerTime = GetServerWorldTimeSeconds() + Rules.GetPhaseTimeLeft();
	KillsToWin = Rules.GetParams().KillsToWin;
	WinnerSlot = int8(Rules.GetWinner());
	LastScorerSlot = int8(InLastScorerSlot);
}

void ASweepSnipePlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ASweepSnipePlayerState, DuelSlot);
}

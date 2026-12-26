// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "Game/DuelRules.h"
#include "SweepSnipeGameState.generated.h"

/** Match state everyone sees. Without scoring it stays in play; the duel game mode drives it through a match. */
UCLASS()
class SWEEPSNIPE_API ASweepSnipeGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Whether players may fire right now. Always true without scoring; in a duel, in play and while waiting for an opponent. */
	bool IsCombatAllowed() const;
	static bool IsCombatAllowed(const UWorld* World);

	bool IsDuel() const { return bIsDuel; }
	SweepSnipe::EDuelPhase GetDuelPhase() const { return static_cast<SweepSnipe::EDuelPhase>(DuelPhase); }
	/** Seconds left in a timed phase (countdown, round over, match over). */
	float GetPhaseTimeLeft() const;
	/** Seconds since the match's first round began. Stops when the match is won; 0 before it starts. */
	float GetMatchSeconds() const;
	int32 GetKillsToWin() const { return KillsToWin; }
	/** The match winner's slot during MatchOver, else INDEX_NONE. */
	int32 GetWinnerSlot() const { return WinnerSlot; }
	/** Who scored the last round's kill, else INDEX_NONE. */
	int32 GetLastScorerSlot() const { return LastScorerSlot; }

	/** Server: publish the duel's state. */
	void SetDuelState(const SweepSnipe::FDuelRules& Rules, int32 InLastScorerSlot);

private:
	UPROPERTY(Replicated)
	bool bIsDuel = false;

	UPROPERTY(Replicated)
	uint8 DuelPhase = uint8(SweepSnipe::EDuelPhase::Playing);

	/** Server world time when the current timed phase ends. */
	UPROPERTY(Replicated)
	double PhaseEndServerTime = 0.0;

	/** Server world times when the match's first round begins and when the match was won. */
	UPROPERTY(Replicated)
	double MatchStartServerTime = 0.0;

	UPROPERTY(Replicated)
	double MatchEndServerTime = 0.0;

	UPROPERTY(Replicated)
	int32 KillsToWin = 0;

	UPROPERTY(Replicated)
	int8 WinnerSlot = INDEX_NONE;

	UPROPERTY(Replicated)
	int8 LastScorerSlot = INDEX_NONE;
};

/** A player's duel slot (0 or 1, which also picks the spawn); the score is APlayerState's. */
UCLASS()
class SWEEPSNIPE_API ASweepSnipePlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	int32 GetDuelSlot() const { return DuelSlot; }
	void SetDuelSlot(int32 Slot) { DuelSlot = int8(Slot); }

private:
	UPROPERTY(Replicated)
	int8 DuelSlot = INDEX_NONE;
};

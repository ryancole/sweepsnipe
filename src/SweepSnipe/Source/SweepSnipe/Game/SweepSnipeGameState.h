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
	/** Who scored the last round's kill; BothSlots if they killed each other at once, INDEX_NONE for nobody. */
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

/** A player's duel slot (0 or 1, which also picks the spawn), and their kills, deaths and assists. APlayerState's score is the kills. */
UCLASS()
class SWEEPSNIPE_API ASweepSnipePlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	int32 GetDuelSlot() const { return DuelSlot; }
	void SetDuelSlot(int32 Slot) { DuelSlot = int8(Slot); }

	/** Players with the same team are on the same side. INDEX_NONE without teams. In a duel, each is a team of one. */
	int32 GetTeam() const { return DuelSlot; }

	int32 GetKills() const { return FMath::RoundToInt(GetScore()); }
	int32 GetDeaths() const { return Deaths; }
	int32 GetAssists() const { return Assists; }

	/** Server: back to no kills, deaths or assists. */
	void ResetScores();

	/**
	 * Server: a death for Victim, a kill for Killer unless that's nobody or the victim, and an assist for each of the other
	 * Attackers. Any of them may be null or have no player state.
	 */
	static void CountKill(const AController* Victim, const AController* Killer, TConstArrayView<AController*> Attackers);

private:
	UPROPERTY(Replicated)
	int8 DuelSlot = INDEX_NONE;

	UPROPERTY(Replicated)
	int32 Deaths = 0;

	UPROPERTY(Replicated)
	int32 Assists = 0;
};

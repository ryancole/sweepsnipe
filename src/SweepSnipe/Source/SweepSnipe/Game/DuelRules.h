// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * The 1v1 duel's match flow as plain logic, so it can be unit tested. The duel game mode feeds it players, kills and
 * time, and acts on what it says (respawn both players, scores).
 *
 *   WaitingForPlayers --(2 players)--> Countdown --(time)--> Playing --(kill)--> RoundOver --(time)--> Countdown ...
 *                                                                    \--(winning kill)--> MatchOver --(time)--> Countdown
 *   Any phase --(fewer than 2 players)--> WaitingForPlayers, scores reset.
 */
namespace SweepSnipe
{
	enum class EDuelPhase : uint8
	{
		WaitingForPlayers,
		Countdown,
		Playing,
		RoundOver,
		MatchOver,
	};

	/** In place of the slot that scored a round: both did, killing each other at once. */
	constexpr int32 BothSlots = 2;

	struct FDuelParams
	{
		int32 KillsToWin = 5;
		float CountdownSeconds = 3.f;
		float RoundOverSeconds = 3.f;
		float MatchOverSeconds = 8.f;
	};

	/** The two duelists are slots 0 and 1. */
	struct SWEEPSNIPE_API FDuelRules
	{
		explicit FDuelRules(const FDuelParams& InParams = FDuelParams()) : Params(InParams) {}

		/** Call whenever the number of players changes. Returns true when both players must be (re)spawned. */
		bool SetPlayerCount(int32 Count);

		/**
		 * A kill. Killer is the scoring slot, or INDEX_NONE when nobody gets the point (the victim's own doing). Only
		 * counts while Playing. Returns true if it counted.
		 * bAnswer: the killer was killed by the victim in the same instant, which has already ended the round. This counts
		 * all the same. If it levels a match just won, the match goes on until someone is ahead.
		 */
		bool OnKill(int32 KillerSlot, int32 VictimSlot, bool bAnswer = false);

		/** Advance time. Returns true when both players must be (re)spawned for a new round. */
		bool Tick(float DeltaSeconds);

		EDuelPhase GetPhase() const { return Phase; }
		float GetPhaseTimeLeft() const { return PhaseTimeLeft; }
		int32 GetScore(int32 Slot) const { return Scores[FMath::Clamp(Slot, 0, 1)]; }
		/** The match winner while MatchOver, else INDEX_NONE. */
		int32 GetWinner() const { return Winner; }
		/** Firing is allowed in play, and while waiting for an opponent (warm-up, nothing scores). */
		bool IsCombatAllowed() const { return Phase == EDuelPhase::Playing || Phase == EDuelPhase::WaitingForPlayers; }
		const FDuelParams& GetParams() const { return Params; }

	private:
		void Enter(EDuelPhase NewPhase);
		void ResetScores();

		FDuelParams Params;
		EDuelPhase Phase = EDuelPhase::WaitingForPlayers;
		float PhaseTimeLeft = 0.f;
		int32 Scores[2] = { 0, 0 };
		int32 Winner = INDEX_NONE;
		int32 PlayerCount = 0;
	};
}

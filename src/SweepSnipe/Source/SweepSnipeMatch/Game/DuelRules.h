// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Game/DuelPhase.h"

/**
 * The 1v1 duel's match flow as plain logic, so it can be unit tested. The duel game mode feeds it players, kills and
 * time, and acts on the phase it's in (who is in the level, scores). Kills don't interrupt play: the game mode
 * respawns whoever died.
 *
 *   Lobby --(2 players, both ready)--> Countdown --(time)--> Playing --(winning kill)--> MatchOver --(time)--> Lobby ...
 *   Any phase --(fewer than 2 players)--> Lobby, scores reset.
 */
namespace SweepSnipe
{
	struct FDuelParams
	{
		int32 KillsToWin = 5;
		float CountdownSeconds = 3.f;
		float MatchOverSeconds = 8.f;
		/** For the last one to get ready once the other is. 0 for as long as they like. */
		float ReadySeconds = 60.f;
	};

	/** The two duelists are slots 0 and 1. */
	struct SWEEPSNIPEMATCH_API FDuelRules
	{
		explicit FDuelRules(const FDuelParams& InParams = FDuelParams()) : Params(InParams) {}

		/** Call whenever the number of players changes. Too few for a match ends it. */
		void SetPlayerCount(int32 Count);

		/** Everyone is ready. Returns true if that starts a match: from the lobby, with two players. */
		bool Start();

		/** In the lobby: someone is ready and waits for someone who isn't. The time for that runs from when it starts. */
		void SetWaiting(bool bNewWaiting);
		/** They've waited long enough. */
		bool IsWaitOver() const { return bWaiting && Params.ReadySeconds > 0.f && PhaseTimeLeft <= 0.f; }

		/**
		 * A kill. Killer is the scoring slot, or INDEX_NONE when nobody gets the point (the victim's own doing). Only
		 * counts while Playing. Returns true if it counted.
		 * bAnswer: the killer was killed by the victim in the same instant, which may already have won the match. This
		 * counts all the same. If it levels the score, play goes on until someone is ahead.
		 */
		bool OnKill(int32 KillerSlot, int32 VictimSlot, bool bAnswer = false);

		/** Advance time. */
		void Tick(float DeltaSeconds);

		EDuelPhase GetPhase() const { return Phase; }
		float GetPhaseTimeLeft() const { return PhaseTimeLeft; }
		int32 GetScore(int32 Slot) const { return Scores[FMath::Clamp(Slot, 0, 1)]; }
		/** The match winner while MatchOver, else INDEX_NONE. */
		int32 GetWinner() const { return Winner; }
		bool IsCombatAllowed() const { return Phase == EDuelPhase::Playing; }
		const FDuelParams& GetParams() const { return Params; }

	private:
		void Enter(EDuelPhase NewPhase);
		void ResetScores();

		FDuelParams Params;
		EDuelPhase Phase = EDuelPhase::Lobby;
		float PhaseTimeLeft = 0.f;
		bool bWaiting = false;
		int32 Scores[2] = { 0, 0 };
		int32 Winner = INDEX_NONE;
		int32 PlayerCount = 0;
	};
}

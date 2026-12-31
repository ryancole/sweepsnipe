// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

namespace SweepSnipe
{
	/** A match is between two teams of 1 to MaxTeamSize players each, not always as many on both sides. */
	inline constexpr int32 NumTeams = 2;
	inline constexpr int32 MaxTeamSize = 4;
	/** The most kills to win that the host can ask for. */
	inline constexpr int32 MaxKillsToWin = 50;

	/** Where a duel is. The server moves it along (FDuelRules, in SweepSnipeMatch); clients show it. */
	enum class EDuelPhase : uint8
	{
		/** Nobody is in the level: players gather and say when they're ready. */
		Lobby,
		Countdown,
		Playing,
		MatchOver,
	};

	/** What everyone gets to know about a duel. */
	struct FDuelStatus
	{
		EDuelPhase Phase = EDuelPhase::Lobby;
		/** Seconds left in a timed phase, or in the lobby for whoever keeps the others waiting. */
		float PhaseTimeLeft = 0.f;
		int32 KillsToWin = 0;
		/** The team that won, during MatchOver, else INDEX_NONE. */
		int32 Winner = INDEX_NONE;
		int32 Scores[NumTeams] = {};
	};
}

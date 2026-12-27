// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

namespace SweepSnipe
{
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
		/** Seconds left in a timed phase, or in the lobby for whoever keeps the other waiting. */
		float PhaseTimeLeft = 0.f;
		int32 KillsToWin = 0;
		/** Slot of the match's winner during MatchOver, else INDEX_NONE. */
		int32 Winner = INDEX_NONE;
	};
}

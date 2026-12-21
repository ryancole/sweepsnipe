// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/DuelRules.h"

namespace SweepSnipe
{
	void FDuelRules::Enter(EDuelPhase NewPhase)
	{
		Phase = NewPhase;
		switch (NewPhase)
		{
		case EDuelPhase::Countdown: PhaseTimeLeft = Params.CountdownSeconds; break;
		case EDuelPhase::RoundOver: PhaseTimeLeft = Params.RoundOverSeconds; break;
		case EDuelPhase::MatchOver: PhaseTimeLeft = Params.MatchOverSeconds; break;
		default: PhaseTimeLeft = 0.f; break;
		}
	}

	void FDuelRules::ResetScores()
	{
		Scores[0] = 0;
		Scores[1] = 0;
		Winner = INDEX_NONE;
	}

	bool FDuelRules::SetPlayerCount(int32 Count)
	{
		const int32 Previous = PlayerCount;
		PlayerCount = Count;
		if (Count < 2)
		{
			if (Phase != EDuelPhase::WaitingForPlayers)
			{
				ResetScores();
				Enter(EDuelPhase::WaitingForPlayers);
			}
			return false;
		}
		if (Previous < 2 && Phase == EDuelPhase::WaitingForPlayers)
		{
			ResetScores();
			Enter(EDuelPhase::Countdown);
			return true;
		}
		return false;
	}

	bool FDuelRules::OnKill(int32 KillerSlot, int32 VictimSlot)
	{
		if (Phase != EDuelPhase::Playing || VictimSlot < 0 || VictimSlot > 1)
		{
			return false;
		}
		if (KillerSlot == 0 || KillerSlot == 1)
		{
			if (KillerSlot != VictimSlot)
			{
				++Scores[KillerSlot];
			}
			if (Scores[KillerSlot] >= Params.KillsToWin)
			{
				Winner = KillerSlot;
				Enter(EDuelPhase::MatchOver);
				return true;
			}
		}
		Enter(EDuelPhase::RoundOver);
		return true;
	}

	bool FDuelRules::Tick(float DeltaSeconds)
	{
		if (Phase == EDuelPhase::WaitingForPlayers || Phase == EDuelPhase::Playing)
		{
			return false;
		}
		PhaseTimeLeft -= DeltaSeconds;
		if (PhaseTimeLeft > 0.f)
		{
			return false;
		}
		switch (Phase)
		{
		case EDuelPhase::Countdown:
			Enter(EDuelPhase::Playing);
			return false;
		case EDuelPhase::MatchOver:
			ResetScores();
			Enter(EDuelPhase::Countdown);
			return true;
		case EDuelPhase::RoundOver:
		default:
			Enter(EDuelPhase::Countdown);
			return true;
		}
	}
}

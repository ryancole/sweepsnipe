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

	bool FDuelRules::OnKill(int32 KillerSlot, int32 VictimSlot, bool bAnswer)
	{
		const bool bCounts = Phase == EDuelPhase::Playing || (bAnswer && (Phase == EDuelPhase::RoundOver || Phase == EDuelPhase::MatchOver));
		if (!bCounts || VictimSlot < 0 || VictimSlot > 1)
		{
			return false;
		}
		if ((KillerSlot == 0 || KillerSlot == 1) && KillerSlot != VictimSlot)
		{
			++Scores[KillerSlot];
		}
		const int32 Leader = Scores[0] > Scores[1] ? 0 : 1;
		const bool bWon = Scores[0] != Scores[1] && Scores[Leader] >= Params.KillsToWin;
		Winner = bWon ? Leader : INDEX_NONE;
		Enter(bWon ? EDuelPhase::MatchOver : EDuelPhase::RoundOver);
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

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/DuelRules.h"

namespace SweepSnipe
{
	void FDuelRules::Enter(EDuelPhase NewPhase)
	{
		Phase = NewPhase;
		bWaiting = false;
		switch (NewPhase)
		{
		case EDuelPhase::Countdown: PhaseTimeLeft = Params.CountdownSeconds; break;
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

	void FDuelRules::SetPlayerCount(int32 Count)
	{
		PlayerCount = Count;
		if (Count < 2 && Phase != EDuelPhase::Lobby)
		{
			ResetScores();
			Enter(EDuelPhase::Lobby);
		}
	}

	bool FDuelRules::Start()
	{
		if (Phase != EDuelPhase::Lobby || PlayerCount < 2)
		{
			return false;
		}
		ResetScores();
		Enter(EDuelPhase::Countdown);
		return true;
	}

	void FDuelRules::SetWaiting(bool bNewWaiting)
	{
		if (Phase == EDuelPhase::Lobby && bWaiting != bNewWaiting)
		{
			bWaiting = bNewWaiting;
			PhaseTimeLeft = bWaiting ? Params.ReadySeconds : 0.f;
		}
	}

	bool FDuelRules::OnKill(int32 KillerSlot, int32 VictimSlot, bool bAnswer)
	{
		const bool bCounts = Phase == EDuelPhase::Playing || (bAnswer && Phase == EDuelPhase::MatchOver);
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
		const EDuelPhase Next = bWon ? EDuelPhase::MatchOver : EDuelPhase::Playing;
		if (Next != Phase)
		{
			Enter(Next);
		}
		return true;
	}

	void FDuelRules::Tick(float DeltaSeconds)
	{
		if (Phase == EDuelPhase::Playing || (Phase == EDuelPhase::Lobby && !bWaiting))
		{
			return;
		}
		PhaseTimeLeft -= DeltaSeconds;
		if (PhaseTimeLeft > 0.f || Phase == EDuelPhase::Lobby)
		{
			return;
		}
		if (Phase == EDuelPhase::Countdown)
		{
			Enter(EDuelPhase::Playing);
			return;
		}
		ResetScores();
		Enter(EDuelPhase::Lobby);
	}
}

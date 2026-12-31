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

	void FDuelRules::SetTeamSizes(int32 First, int32 Second)
	{
		TeamSizes[0] = First;
		TeamSizes[1] = Second;
		if (!HasBothTeams() && Phase != EDuelPhase::Lobby)
		{
			ResetScores();
			Enter(EDuelPhase::Lobby);
		}
	}

	void FDuelRules::SetKillsToWin(int32 Kills)
	{
		if (Phase == EDuelPhase::Lobby)
		{
			Params.KillsToWin = FMath::Max(1, Kills);
		}
	}

	bool FDuelRules::Start()
	{
		if (Phase != EDuelPhase::Lobby || !HasBothTeams())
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

	bool FDuelRules::OnKill(int32 KillerTeam, int32 VictimTeam, bool bAnswer)
	{
		const bool bCounts = Phase == EDuelPhase::Playing || (bAnswer && Phase == EDuelPhase::MatchOver);
		if (!bCounts || VictimTeam < 0 || VictimTeam >= NumTeams)
		{
			return false;
		}
		if (KillerTeam >= 0 && KillerTeam < NumTeams)
		{
			Scores[KillerTeam] += KillerTeam == VictimTeam ? -1 : 1;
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

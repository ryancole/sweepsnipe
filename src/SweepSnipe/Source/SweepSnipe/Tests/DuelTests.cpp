// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/DuelRules.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SweepSnipe;

namespace SweepSnipeDuelTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	FDuelParams Params()
	{
		FDuelParams P;
		P.KillsToWin = 2;
		P.CountdownSeconds = 3.f;
		P.RoundOverSeconds = 2.f;
		P.MatchOverSeconds = 5.f;
		return P;
	}
}

using namespace SweepSnipeDuelTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeDuelFlowTest, "SweepSnipe.Game.DuelFlow", TestFlags)
bool FSweepSnipeDuelFlowTest::RunTest(const FString& Parameters)
{
	FDuelRules Rules(Params());
	TestTrue(TEXT("Starts waiting"), Rules.GetPhase() == EDuelPhase::WaitingForPlayers);
	TestTrue(TEXT("Warm-up allows firing"), Rules.IsCombatAllowed());
	TestFalse(TEXT("One player: nothing starts"), Rules.SetPlayerCount(1));
	TestFalse(TEXT("Warm-up kills don't count"), Rules.OnKill(0, 1));

	TestTrue(TEXT("Second player: respawn both"), Rules.SetPlayerCount(2));
	TestTrue(TEXT("Countdown"), Rules.GetPhase() == EDuelPhase::Countdown);
	TestFalse(TEXT("No firing in the countdown"), Rules.IsCombatAllowed());
	TestFalse(TEXT("Countdown kills don't count"), Rules.OnKill(0, 1));
	TestFalse(TEXT("Still counting down"), Rules.Tick(2.f));
	TestFalse(TEXT("Countdown ends without a respawn"), Rules.Tick(1.5f));
	TestTrue(TEXT("Playing"), Rules.GetPhase() == EDuelPhase::Playing);
	TestTrue(TEXT("Firing allowed"), Rules.IsCombatAllowed());

	TestTrue(TEXT("Kill counts"), Rules.OnKill(1, 0));
	TestEqual(TEXT("Slot 1 scored"), Rules.GetScore(1), 1);
	TestTrue(TEXT("Round over"), Rules.GetPhase() == EDuelPhase::RoundOver);
	TestFalse(TEXT("A second kill in the same round doesn't count"), Rules.OnKill(0, 1));
	TestEqual(TEXT("Slot 0 still 0"), Rules.GetScore(0), 0);
	TestTrue(TEXT("Round over ends with a respawn"), Rules.Tick(2.5f));
	TestTrue(TEXT("Next countdown"), Rules.GetPhase() == EDuelPhase::Countdown);
	Rules.Tick(3.5f);

	// A death nobody scores (the victim's own doing) ends the round without a point.
	TestTrue(TEXT("Unscored death ends the round"), Rules.OnKill(INDEX_NONE, 1));
	TestEqual(TEXT("No point for slot 0"), Rules.GetScore(0), 0);
	TestEqual(TEXT("No point for slot 1"), Rules.GetScore(1), 1);
	Rules.Tick(2.5f);
	Rules.Tick(3.5f);

	TestTrue(TEXT("Winning kill"), Rules.OnKill(1, 0));
	TestTrue(TEXT("Match over"), Rules.GetPhase() == EDuelPhase::MatchOver);
	TestEqual(TEXT("Winner"), Rules.GetWinner(), 1);
	TestFalse(TEXT("Result still showing"), Rules.Tick(4.f));
	TestTrue(TEXT("New match respawns both"), Rules.Tick(1.5f));
	TestTrue(TEXT("New match counts down"), Rules.GetPhase() == EDuelPhase::Countdown);
	TestEqual(TEXT("Scores reset"), Rules.GetScore(0) + Rules.GetScore(1), 0);
	TestEqual(TEXT("No winner"), Rules.GetWinner(), int32(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeDuelLeaveTest, "SweepSnipe.Game.DuelPlayerLeaves", TestFlags)
bool FSweepSnipeDuelLeaveTest::RunTest(const FString& Parameters)
{
	FDuelRules Rules(Params());
	Rules.SetPlayerCount(2);
	Rules.Tick(3.5f);
	Rules.OnKill(0, 1);
	TestEqual(TEXT("Scored"), Rules.GetScore(0), 1);

	Rules.SetPlayerCount(1);
	TestTrue(TEXT("Back to waiting"), Rules.GetPhase() == EDuelPhase::WaitingForPlayers);
	TestEqual(TEXT("Scores reset"), Rules.GetScore(0), 0);
	TestFalse(TEXT("Waiting doesn't time out"), Rules.Tick(100.f));
	TestTrue(TEXT("Rejoin starts a new match"), Rules.SetPlayerCount(2));
	TestFalse(TEXT("A count change mid-match doesn't restart it"), Rules.SetPlayerCount(2));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

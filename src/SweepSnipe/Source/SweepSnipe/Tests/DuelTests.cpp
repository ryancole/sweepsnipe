// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/DuelRules.h"
#include "Game/SweepSnipeTravelSubsystem.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeJoinAddressTest, "SweepSnipe.Game.JoinAddress", TestFlags)
bool FSweepSnipeJoinAddressTest::RunTest(const FString& Parameters)
{
	auto Normalized = [](const TCHAR* Input)
	{
		FString Address;
		return USweepSnipeTravelSubsystem::NormalizeAddress(Input, Address) ? Address : FString(TEXT("invalid"));
	};
	TestEqual(TEXT("Default port, spaces trimmed"), Normalized(TEXT(" 192.168.1.20 ")), FString(TEXT("192.168.1.20:7777")));
	TestEqual(TEXT("Own port"), Normalized(TEXT("localhost:7778")), FString(TEXT("localhost:7778")));
	for (const TCHAR* Bad : { TEXT(""), TEXT(":7777"), TEXT("host:"), TEXT("host:0"), TEXT("host:99999"), TEXT("a:1:2"), TEXT("/Game/Maps/Duel"), TEXT("host?listen"), TEXT("two words") })
	{
		TestEqual(FString::Printf(TEXT("Rejects '%s'"), Bad), Normalized(Bad), FString(TEXT("invalid")));
	}
	return true;
}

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

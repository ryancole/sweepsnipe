// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "UI/HudMath.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SweepSnipe;

namespace SweepSnipeHudTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

using namespace SweepSnipeHudTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeMotionTrackerTest, "SweepSnipe.UI.MotionTracker", TestFlags)
bool FSweepSnipeMotionTrackerTest::RunTest(const FString& Parameters)
{
	const FVector Viewer(100.0, 200.0, 300.0);
	FVector2f Position;
	TestTrue(TEXT("Ahead is in range"), FindTrackerPosition(Viewer, 0.f, Viewer + FVector(500.0, 0.0, 0.0), 1000.f, Position));
	TestTrue(TEXT("Ahead is up"), Position.Equals(FVector2f(0.f, -0.5f), 1e-4f));
	TestTrue(TEXT("To the right"), FindTrackerPosition(Viewer, 0.f, Viewer + FVector(0.0, 500.0, 0.0), 1000.f, Position) && Position.Equals(FVector2f(0.5f, 0.f), 1e-4f));
	TestTrue(TEXT("Turns with the view"), FindTrackerPosition(Viewer, 90.f, Viewer + FVector(0.0, 500.0, 0.0), 1000.f, Position) && Position.Equals(FVector2f(0.f, -0.5f), 1e-4f));
	TestTrue(TEXT("Height is ignored"), FindTrackerPosition(Viewer, 0.f, Viewer + FVector(500.0, 0.0, 5000.0), 1000.f, Position) && Position.Equals(FVector2f(0.f, -0.5f), 1e-4f));
	TestFalse(TEXT("Out of range"), FindTrackerPosition(Viewer, 0.f, Viewer + FVector(1001.0, 0.0, 0.0), 1000.f, Position));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeHudReadoutTest, "SweepSnipe.UI.Readouts", TestFlags)
bool FSweepSnipeHudReadoutTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Clock"), FormatClock(490.9f), FString(TEXT("8:10")));
	TestEqual(TEXT("Clock pads seconds"), FormatClock(5.f), FString(TEXT("0:05")));
	TestEqual(TEXT("Clock never goes below zero"), FormatClock(-3.f), FString(TEXT("0:00")));
	TestEqual(TEXT("Distance"), FormatDistance(12840.f), FString(TEXT("128m")));
	TestEqual(TEXT("Nothing in range"), FormatDistance(-1.f), FString(TEXT("---")));
	TestEqual(TEXT("Looking up"), FormatElevation(3.24f), FString(TEXT("+3.2")));
	TestEqual(TEXT("Looking down, from an unwound pitch"), FormatElevation(359.5f), FString(TEXT("-0.5")));
	TestEqual(TEXT("Level has one sign"), FormatElevation(-0.01f), FString(TEXT("+0.0")));
	TestEqual(TEXT("A cone as wide as the view reaches its edge"), SpreadRadius(45.f, 90.f, 1000.f), 500.f, 0.01f);

	FShieldFlash Flash;
	TestFalse(TEXT("Full"), Flash.Update(1.f, 0.25f));
	TestFalse(TEXT("Damaged but not low"), Flash.Update(0.5f, 0.25f));
	TestTrue(TEXT("Gone"), Flash.Update(0.f, 0.25f));
	TestTrue(TEXT("Still gone"), Flash.Update(0.f, 0.25f));
	TestFalse(TEXT("Refilling"), Flash.Update(0.1f, 0.25f));
	TestFalse(TEXT("Still refilling, between updates from the server"), Flash.Update(0.1f, 0.25f));
	TestTrue(TEXT("Hit again"), Flash.Update(0.05f, 0.25f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeScoreRankTest, "SweepSnipe.UI.ScoreRank", TestFlags)
bool FSweepSnipeScoreRankTest::RunTest(const FString& Parameters)
{
	TArray<FScoreLine> Lines = { { TEXT("E"), 1, 2, 1 }, { TEXT("D"), 1, 2, 1 }, { TEXT("C"), 1, 2, 3 }, { TEXT("B"), 1, 0, 0 }, { TEXT("A"), 4, 9, 0 } };
	RankScores(Lines);
	FString Order;
	for (const FScoreLine& Line : Lines)
	{
		Order += Line.Name;
	}
	TestEqual(TEXT("Kills, then deaths, then assists, then name"), Order, FString(TEXT("ABCDE")));

	// Name, kills, deaths, assists, mine, friendly, team.
	auto Teams = [](int32 MyKills)
	{
		TArray<FScoreLine> Players = { { TEXT("Foe2"), 1, 0, 0, false, false, 0 }, { TEXT("Me"), MyKills, 0, 0, true, true, 1 }, { TEXT("Foe1"), 5, 0, 0, false, false, 0 }, { TEXT("Mate"), 3, 0, 0, false, true, 1 }, { TEXT("Rival"), 7, 0, 0, false, false, 2 } };
		RankScores(Players);
		return FString::JoinBy(Players, TEXT(" "), [](const FScoreLine& Line) { return Line.Name; });
	};
	TestEqual(TEXT("Yours first even when behind, then most kills"), Teams(1), FString(TEXT("Mate Me Rival Foe1 Foe2")));
	TestEqual(TEXT("And when ahead"), Teams(9), FString(TEXT("Me Mate Rival Foe1 Foe2")));

	TestEqual(TEXT("KDA"), FormatKda(FScoreLine{ TEXT(""), 19, 11, 2 }.GetKda()), FString(TEXT("8.7")));
	TestEqual(TEXT("KDA below zero"), FormatKda(FScoreLine{ TEXT(""), 3, 9, 4 }.GetKda()), FString(TEXT("-4.7")));
	TestEqual(TEXT("KDA has no negative zero"), FormatKda(-0.01f), FString(TEXT("0.0")));
	return true;
}

#endif

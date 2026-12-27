// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SpawnWeights.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SweepSnipe;

namespace SweepSnipeSpawnTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** Halo 3's figures, with tiles of 1 m. */
	FSpawnParams Params()
	{
		FSpawnParams P;
		P.Enemy = { -500.f, 100.f, 600.f };
		P.Ally = { 500.f, 100.f, 600.f };
		P.Death = { -700.f, 250.f, 600.f };
		return P;
	}

	const FSpawnPlayer Me{ 1, 0 };
	const FSpawnPlayer Mate{ 2, 0 };
	const FSpawnPlayer Foe{ 3, 1 };
}

using namespace SweepSnipeSpawnTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeSpawnWeightTest, "SweepSnipe.Game.SpawnWeights", TestFlags)
bool FSweepSnipeSpawnWeightTest::RunTest(const FString& Parameters)
{
	const FSpawnParams P = Params();
	const FVector Point = FVector::ZeroVector;
	FSpawnHistory History;
	auto Weight = [&](double Time, const FSpawnPlayer& Player = Me) { return History.Weigh(Player, Point, Time, P); };
	auto At = [](double Metres) { return FVector(0.0, 0.0, Metres * 100.0); }; // Height counts like any distance.

	TestEqual(TEXT("Nobody around"), Weight(0.0), 1000.f);
	History.AddPresence(Foe, At(1.0), 0.0);
	TestEqual(TEXT("An opponent beside it"), Weight(0.0), 500.f);
	TestEqual(TEXT("To themselves they're nothing"), Weight(0.0, Foe), 1000.f);
	History.AddPresence(Foe, At(20.0), 1.0);
	History.AddPresence(Foe, At(0.5), 2.0);
	TestEqual(TEXT("Counts once, by the nearest"), Weight(6.9), 500.f);
	TestEqual(TEXT("For 7 s"), Weight(9.1), 1000.f);

	History.Reset();
	History.AddPresence(Foe, At(5.0), 0.0);
	TestEqual(TEXT("Less from further"), Weight(0.0), 900.f, 0.1f);
	History.Reset();
	History.AddPresence(Foe, At(6.0), 0.0);
	TestEqual(TEXT("Nothing from far off"), Weight(0.0), 1000.f);

	History.Reset();
	History.AddPresence(Mate, At(1.0), 0.0);
	TestEqual(TEXT("A teammate draws you"), Weight(0.0), 1500.f);
	History.AddDeath(Mate, At(1.0), 0.0);
	TestEqual(TEXT("Dead, they put you off"), Weight(0.0), 300.f);
	TestEqual(TEXT("But not their opponents"), Weight(0.0, Foe), 1000.f);
	TestEqual(TEXT("Less with time"), Weight(5.0), 800.f, 0.1f);
	TestEqual(TEXT("Until it's over"), Weight(7.0), 1000.f, 0.1f);
	TestEqual(TEXT("For good"), Weight(20.0), 1000.f);

	History.Reset();
	History.AddDeath(Me, At(1.0), 0.0);
	History.AddDeath(Me, At(1.0), 3.0);
	TestEqual(TEXT("Your own deaths add up"), Weight(3.0), -100.f, 0.1f);
	History.Prune(8.0, P);
	TestEqual(TEXT("Pruning keeps what counts"), Weight(8.0), 800.f, 0.1f);
	History.Forget(Me.Id);
	TestEqual(TEXT("Forgotten"), Weight(8.0), 1000.f);

	const FSpawnPlayer Loner{ 4, INDEX_NONE };
	History.Reset();
	History.AddPresence({ 5, INDEX_NONE }, At(1.0), 0.0);
	TestEqual(TEXT("Without teams everyone is an opponent"), Weight(0.0, Loner), 500.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeSpawnPickTest, "SweepSnipe.Game.SpawnPick", TestFlags)
bool FSweepSnipeSpawnPickTest::RunTest(const FString& Parameters)
{
	FRandomStream Random(7);
	TestEqual(TEXT("None"), PickHeaviest({}, Random), int32(INDEX_NONE));
	int32 Times[4] = {};
	for (int32 Try = 0; Try < 3000; ++Try)
	{
		++Times[PickHeaviest({ 1000.f, 900.f, 1000.f, 1000.f }, Random)];
	}
	TestEqual(TEXT("Never a lighter one"), Times[1], 0);
	TestTrue(TEXT("Equals share evenly"), FMath::Min3(Times[0], Times[2], Times[3]) > 850);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

// Copyright Epic Games, Inc. All Rights Reserved.

#include "AIController.h"
#include "Bot/BotMath.h"
#include "Bot/SweepSnipeBotController.h"
#include "Combat/VitalsComponent.h"
#include "Misc/AutomationTest.h"
#include "Player/SweepSnipeCharacter.h"
#include "Tests/TestWorld.h"
#include "Weapons/MeleeComponent.h"
#include "Weapons/RocketLauncherComponent.h"
#include "Weapons/SniperRifleComponent.h"
#include "Weapons/WeaponSlotsComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SweepSnipe::Bots;

namespace SweepSnipeBotTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

using namespace SweepSnipeBotTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeBotPlacesTest, "SweepSnipe.Bots.Places", TestFlags)
bool FSweepSnipeBotPlacesTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Alone in a duel, a bot joins"), BotsToKeep(1, 1, 2), 1);
	TestEqual(TEXT("And makes way for a human"), BotsToKeep(1, 2, 2), 0);
	TestEqual(TEXT("Two bots duel each other"), BotsToKeep(2, 0, 2), 2);
	TestEqual(TEXT("One leaves for a human"), BotsToKeep(2, 1, 2), 1);
	TestEqual(TEXT("No more than wanted"), BotsToKeep(3, 1, 9), 3);
	TestEqual(TEXT("Never negative"), BotsToKeep(-1, 3, 2), 0);
	auto Shared = [](const TCHAR* Text) { return FString::JoinBy(ParseTeamBots(Text, 4), TEXT("v"), [](int32 Count) { return FString::FromInt(Count); }); };
	TestEqual(TEXT("None"), Shared(TEXT("")), FString(TEXT("0v0")));
	TestEqual(TEXT("One is the opponent"), Shared(TEXT("1")), FString(TEXT("0v1")));
	TestEqual(TEXT("Two bots can duel"), Shared(TEXT("2")), FString(TEXT("1v1")));
	TestEqual(TEXT("Beside one human, even teams"), Shared(TEXT("7")), FString(TEXT("3v4")));
	TestEqual(TEXT("As many as fit"), Shared(TEXT("20")), FString(TEXT("4v4")));
	TestEqual(TEXT("By team"), Shared(TEXT("2v9")), FString(TEXT("2v4")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeBotOptionsTest, "SweepSnipe.Bots.Options", TestFlags)
bool FSweepSnipeBotOptionsTest::RunTest(const FString& Parameters)
{
	EBotDifficulty Difficulty = EBotDifficulty::Normal;
	TestTrue(TEXT("Any case"), ParseDifficulty(TEXT("hard"), Difficulty) && Difficulty == EBotDifficulty::Hard);
	TestFalse(TEXT("Unknown"), ParseDifficulty(TEXT("brutal"), Difficulty));
	TestFalse(TEXT("Empty"), ParseDifficulty(FString(), Difficulty));
	TestTrue(TEXT("Left alone"), Difficulty == EBotDifficulty::Hard);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeBotSweepTest, "SweepSnipe.Bots.Sweep", TestFlags)
bool FSweepSnipeBotSweepTest::RunTest(const FString& Parameters)
{
	// Whenever it starts and whichever way it goes, the tick that fires sweeps across the middle at full speed.
	constexpr double Tick = 1.0 / 30.0;
	constexpr float PerTick = 0.5f;
	for (int32 Step = 0; Step < 50; ++Step)
	{
		const double Now = 100.0 + Step * 0.0071;
		const float Side = Step % 2 ? 1.f : -1.f;
		const FSweepPlan Plan = FSweepPlan::Make(Now, Tick, PerTick, Side, 0.f);
		TestEqual(TEXT("Starts where it was held"), Plan.OffsetAt(Now), Plan.StartOffset(), 1.e-3f);
		TestTrue(TEXT("Doesn't dawdle"), Plan.CrossTime - Now < 3.0 * Tick);
		const float Before = Plan.OffsetAt(Plan.PressTick * Tick);
		const float After = Plan.OffsetAt((Plan.PressTick + 1) * Tick);
		TestEqual(TEXT("From one side"), Before, -Side * PerTick * 0.5f, 1.e-3f);
		TestEqual(TEXT("To the other"), After, Side * PerTick * 0.5f, 1.e-3f);
		TestTrue(TEXT("Pressed for that tick"), Plan.ShouldPress(Plan.PressTick) && !Plan.ShouldPress(Plan.PressTick - 1));
		TestTrue(TEXT("Follows through"), !Plan.IsOver((Plan.PressTick + 1) * Tick) && Plan.IsOver((Plan.PressTick + 3) * Tick));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeBotAimTest, "SweepSnipe.Bots.Aim", TestFlags)
bool FSweepSnipeBotAimTest::RunTest(const FString& Parameters)
{
	// Turning: across the wrap at 180 degrees the short way, capped, and it gets there.
	const FRotator Goal(5.0, -170.0, 0.0);
	FRotator Aim(0.0, 170.0, 0.0);
	const FRotator First = TurnToward(Aim, Goal, Goal, 60.f, 0.01f);
	TestEqual(TEXT("No faster than allowed"), AngleBetween(Aim, First), 0.6f, 0.02f);
	for (int32 Frame = 0; Frame < 120; ++Frame)
	{
		Aim = TurnToward(Aim, Goal, Goal, 300.f, 1.f / 60.f);
	}
	TestTrue(TEXT("Arrives"), AngleBetween(Aim, Goal) < 0.01f);
	TestEqual(TEXT("Keeps up with a goal that moves"), AngleBetween(TurnToward(Goal, Goal, Goal + FRotator(0.0, 3.0, 0.0), 300.f, 0.01f), Goal + FRotator(0.0, 3.0, 0.0)), 0.f, 0.01f);

	// Tracking: right for a steady runner, behind just after a turn.
	FTrackedPoint Track;
	const FVector Velocity(0.0, 600.0, 0.0);
	double Time = 0.0;
	for (; Time < 1.0; Time += 1.0 / 60.0)
	{
		Track.Add(Time, Velocity * Time);
	}
	TestTrue(TEXT("Leads a steady runner"), Track.Predict(Time, 0.1f).Equals(Velocity * Time, 1.0));
	const FVector Turn = Velocity * Time;
	for (int32 Frame = 0; Frame < 6; ++Frame, Time += 1.0 / 60.0)
	{
		Track.Add(Time, Turn - Velocity * (Frame / 60.0));
	}
	TestTrue(TEXT("Fooled by a turn"), FVector::Dist(Track.Predict(Time, 0.1f), Turn - Velocity * 0.1) > 50.0);

	// Grenades: launched at the angle it says, one lands where it was meant to.
	for (const FVector2f& Target : { FVector2f(1500.f, 0.f), FVector2f(2500.f, 300.f), FVector2f(2000.f, -400.f) })
	{
		float Pitch = 0.f;
		TestTrue(TEXT("In reach"), LaunchPitch(Target.X, Target.Y, 2100.f, 980.f, Pitch));
		const float Radians = FMath::DegreesToRadians(Pitch);
		const float Seconds = Target.X / (2100.f * FMath::Cos(Radians));
		TestEqual(TEXT("Lands on it"), 2100.f * FMath::Sin(Radians) * Seconds - 490.f * Seconds * Seconds, Target.Y, 1.f);
	}
	float Pitch = 0.f;
	TestFalse(TEXT("Out of reach"), LaunchPitch(10000.f, 0.f, 2100.f, 980.f, Pitch));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeMeleeBotTest, "SweepSnipe.Melee.Bots", TestFlags)
bool FSweepSnipeMeleeBotTest::RunTest(const FString& Parameters)
{
	// Someone standing close in front of a bot gets hit with the rifle, not shot at.
	SweepSnipeTests::FTestWorld Test;
	ASweepSnipeCharacter* Victim = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(250, 0, 91), FRotator(0.0, 180.0, 0.0));
	Test.World->SpawnActor<AAIController>()->Possess(Victim);
	ASweepSnipeCharacter* Character = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, 0, 91), FRotator::ZeroRotator);
	ASweepSnipeBotController* Bot = Test.World->SpawnActor<ASweepSnipeBotController>();
	Bot->SetDifficulty(EBotDifficulty::Normal);
	Bot->Possess(Character);
	const int32 Rounds = Character->GetRifle()->GetMagazineAmmo();
	for (int32 Step = 0; Step < 50 && !Victim->GetVitals()->IsDead(); ++Step)
	{
		Test.Run(0.1f);
	}
	TestTrue(TEXT("Kills them"), Victim->GetVitals()->IsDead());
	TestTrue(TEXT("With a melee"), Character->GetMelee()->WasLastHitKill());
	TestEqual(TEXT("Without a shot"), Character->GetRifle()->GetMagazineAmmo(), Rounds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeRocketBotTest, "SweepSnipe.Rockets.Bots", TestFlags)
bool FSweepSnipeRocketBotTest::RunTest(const FString& Parameters)
{
	// A bot with a launcher uses it on someone at middling range, without killing itself, and the rifle on someone far off.
	for (const double Distance : { 2000.0, 9000.0 })
	{
		SweepSnipeTests::FTestWorld Test;
		ASweepSnipeCharacter* Victim = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(Distance, 0, 91), FRotator(0.0, 180.0, 0.0));
		Test.World->SpawnActor<AAIController>()->Possess(Victim);
		Test.Box(FVector(Distance, 0, -50), FVector(20, 20, 1));
		ASweepSnipeCharacter* Character = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, 0, 91), FRotator::ZeroRotator);
		ASweepSnipeBotController* Bot = Test.World->SpawnActor<ASweepSnipeBotController>();
		Bot->SetDifficulty(EBotDifficulty::Normal);
		Bot->Possess(Character);
		Character->GetLauncher()->PickUp(8);
		const int32 Rounds = Character->GetRifle()->GetMagazineAmmo();
		const bool bRockets = Distance < 5000.0;
		for (int32 Step = 0; Step < (bRockets ? 100 : 40) && !Victim->GetVitals()->IsDead(); ++Step)
		{
			Test.Run(0.1f);
		}
		if (bRockets)
		{
			TestTrue(TEXT("Kills with a rocket"), Victim->GetVitals()->IsDead() && Character->GetLauncher()->WasLastHitKill() && Character->GetRifle()->GetMagazineAmmo() == Rounds);
			TestFalse(TEXT("And lives"), Character->GetVitals()->IsDead());
		}
		else
		{
			TestTrue(TEXT("Keeps to the rifle"), Character->GetWeaponSlots()->GetHeld() == EHeldWeapon::Rifle && Character->GetLauncher()->GetRockets() == 8);
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

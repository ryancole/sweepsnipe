// Copyright Epic Games, Inc. All Rights Reserved.

#include "AIController.h"
#include "Bot/SweepSnipeBotController.h"
#include "Combat/MeleeMath.h"
#include "Combat/VitalsComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Game/DuelRules.h"
#include "Misc/AutomationTest.h"
#include "Player/MeleeAnimation.h"
#include "Player/SweepSnipeCharacter.h"
#include "Settings/SweepSnipeSettings.h"
#include "Tests/TestWorld.h"
#include "Weapons/GrenadeComponent.h"
#include "Weapons/MeleeComponent.h"
#include "Weapons/SniperRifleComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SweepSnipe;
using namespace SweepSnipeTests;

namespace SweepSnipeMeleeTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** Someone with a controller, so their keys work. */
	ASweepSnipeCharacter* Player(FTestWorld& Test, const FVector& Feet, float Yaw)
	{
		const FRotator Facing(0.f, Yaw, 0.f);
		ASweepSnipeCharacter* Character = Test.World->SpawnActor<ASweepSnipeCharacter>(Feet + FVector(0, 0, 91), Facing);
		AAIController* Controller = Test.World->SpawnActor<AAIController>();
		Controller->Possess(Character);
		Controller->SetControlRotation(Facing);
		return Character;
	}

	UVitalsComponent* VitalsOf(const AActor* Actor) { return Actor->FindComponentByClass<UVitalsComponent>(); }

	void DropShield(const AActor* Actor)
	{
		VitalsOf(Actor)->ApplyBlast(USweepSnipeSettings::Get().MaxShield, false, nullptr, Actor->GetActorLocation(), FVector::UpVector);
	}
}

using namespace SweepSnipeMeleeTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeMeleeMathTest, "SweepSnipe.Melee.Reach", TestFlags)
bool FSweepSnipeMeleeMathTest::RunTest(const FString& Parameters)
{
	auto Body = [](const FVector& Middle, int32 Target)
	{
		Ballistics::FSectionCapsule Capsule;
		Capsule.A = Middle - FVector(0, 0, 40);
		Capsule.B = Middle + FVector(0, 0, 40);
		Capsule.Radius = 20.f;
		Capsule.TargetIndex = Target;
		return Capsule;
	};
	auto Clear = [](const FVector&, const FVector&) { return false; };
	const Ballistics::FAimSample View;

	const TOptional<Melee::FReached> Nearest = Melee::FindTarget(View, 150.f, 30.f, TArray{ Body(FVector(140, 0, 0), 1), Body(FVector(100, 20, 0), 2) }, Clear);
	TestTrue(TEXT("The nearest of two"), Nearest && Nearest->TargetIndex == 2 && Nearest->Distance < 85.f);
	TestFalse(TEXT("Out of reach"), Melee::FindTarget(View, 150.f, 30.f, TArray{ Body(FVector(180, 0, 0), 1) }, Clear).IsSet());
	TestFalse(TEXT("Off to the side"), Melee::FindTarget(View, 150.f, 30.f, TArray{ Body(FVector(0, 100, 0), 1) }, Clear).IsSet());
	TestFalse(TEXT("Behind"), Melee::FindTarget(View, 150.f, 30.f, TArray{ Body(FVector(-80, 0, 0), 1) }, Clear).IsSet());
	TestFalse(TEXT("Behind something"), Melee::FindTarget(View, 150.f, 30.f, TArray{ Body(FVector(100, 0, 0), 1) }, [](const FVector&, const FVector&) { return true; }).IsSet());

	TestTrue(TEXT("Into the back"), Melee::IsFromBehind(FVector(1, 0.2, -0.8), FVector::ForwardVector, 60.f));
	TestFalse(TEXT("Into the side"), Melee::IsFromBehind(FVector::RightVector, FVector::ForwardVector, 60.f));
	TestFalse(TEXT("Into the face"), Melee::IsFromBehind(-FVector::ForwardVector, FVector::ForwardVector, 60.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeMeleeDamageTest, "SweepSnipe.Melee.Damage", TestFlags)
bool FSweepSnipeMeleeDamageTest::RunTest(const FString& Parameters)
{
	const float Swing = USweepSnipeSettings::Get().MeleeSeconds + 0.05f;
	{
		// Face to face: the first takes the shield, the second kills.
		FTestWorld Test;
		ASweepSnipeCharacter* Attacker = Player(Test, FVector::ZeroVector, 0.f);
		ASweepSnipeCharacter* Victim = Player(Test, FVector(120, 0, 0), 180.f);
		Test.Run(0.5f);
		Attacker->GetMelee()->PressMelee();
		TestEqual(TEXT("Not at once"), VitalsOf(Victim)->GetShieldFraction(), 1.f);
		Test.Run(0.4f);
		TestTrue(TEXT("The shield is gone, its owner isn't"), VitalsOf(Victim)->GetShield() <= 0.f && !VitalsOf(Victim)->IsDead());
		Attacker->GetMelee()->PressMelee();
		Test.Run(0.3f);
		TestFalse(TEXT("No second blow while the first is still going"), VitalsOf(Victim)->IsDead());
		Test.Run(Swing - 0.7f);
		Attacker->GetMelee()->PressMelee();
		Test.Run(0.4f);
		TestTrue(TEXT("Two blows kill"), VitalsOf(Victim)->IsDead());
		TestTrue(TEXT("The attacker hears of it"), Attacker->GetMelee()->WasLastHitKill() && !Attacker->GetMelee()->WasLastHitFromBehind());
		TestEqual(TEXT("At no cost"), VitalsOf(Attacker)->GetShieldFraction(), 1.f);
	}
	{
		// One is enough without a shield, or from behind.
		FTestWorld Test;
		ASweepSnipeCharacter* Attacker = Player(Test, FVector::ZeroVector, 0.f);
		ASweepSnipeCharacter* Victim = Player(Test, FVector(120, 0, 0), 180.f);
		ASweepSnipeCharacter* Sneak = Player(Test, FVector(0, 2000, 0), 0.f);
		ASweepSnipeCharacter* Unaware = Player(Test, FVector(120, 2000, 0), 0.f);
		Test.Run(0.5f);
		DropShield(Victim);
		Attacker->GetMelee()->PressMelee();
		Sneak->GetMelee()->PressMelee();
		Test.Run(0.4f);
		TestTrue(TEXT("Kills without a shield"), VitalsOf(Victim)->IsDead());
		TestTrue(TEXT("Kills from behind"), VitalsOf(Unaware)->IsDead() && Sneak->GetMelee()->WasLastHitFromBehind());
	}
	{
		// Not through a wall.
		FTestWorld Test;
		ASweepSnipeCharacter* Attacker = Player(Test, FVector::ZeroVector, 0.f);
		ASweepSnipeCharacter* Victim = Player(Test, FVector(120, 0, 0), 180.f);
		Test.Box(FVector(60, 0, 150), FVector(0.1, 4, 3));
		Test.Run(0.5f);
		Attacker->GetMelee()->PressMelee();
		Test.Run(0.5f);
		TestEqual(TEXT("A wall stops it"), VitalsOf(Victim)->GetShieldFraction(), 1.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeMeleeLungeTest, "SweepSnipe.Melee.Lunge", TestFlags)
bool FSweepSnipeMeleeLungeTest::RunTest(const FString& Parameters)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const double Edge = Settings.WuToCm(Settings.MeleeLungeRangeWU);
	for (const bool bInAir : { false, true })
	{
		FTestWorld Test;
		ASweepSnipeCharacter* Attacker = Player(Test, FVector::ZeroVector, 0.f);
		ASweepSnipeCharacter* Victim = Player(Test, FVector(Edge, 0, 0), 180.f);
		Test.Run(0.5f);
		if (bInAir)
		{
			Attacker->Jump();
			Test.Run(0.1f);
		}
		Attacker->GetMelee()->PressMelee();
		Test.Run(0.3f);
		const double Moved = Attacker->GetActorLocation().X;
		AddInfo(FString::Printf(TEXT("MELEE lunged %.0f of %.0f cm%s"), Moved, Edge, bInAir ? TEXT(" from a jump") : TEXT("")));
		TestTrue(TEXT("Closes the distance"), Moved > Edge - 160.0);
		TestTrue(TEXT("And hits"), VitalsOf(Victim)->GetShieldFraction() < 1.f);
		Test.Run(0.8f);
		TestTrue(TEXT("Then stops"), Attacker->GetVelocity().Size2D() < 10.0 && Attacker->GetActorLocation().X < Edge - 60.0);
	}
	{
		// Too far, or nobody there: no lunge, no hit.
		FTestWorld Test;
		ASweepSnipeCharacter* Attacker = Player(Test, FVector::ZeroVector, 0.f);
		ASweepSnipeCharacter* Victim = Player(Test, FVector(Edge + 100, 0, 0), 180.f);
		Test.Run(0.5f);
		Attacker->GetMelee()->PressMelee();
		Test.Run(0.5f);
		TestTrue(TEXT("Stays put"), Attacker->GetActorLocation().Size2D() < 5.0);
		TestEqual(TEXT("Misses"), VitalsOf(Victim)->GetShieldFraction(), 1.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeMeleeTradeTest, "SweepSnipe.Melee.Trade", TestFlags)
bool FSweepSnipeMeleeTradeTest::RunTest(const FString& Parameters)
{
	// The second swings a moment after the first, before the first's blow lands.
	auto Fight = [](FTestWorld& Test, bool bSecondShielded, float Delay)
	{
		ASweepSnipeCharacter* First = Player(Test, FVector::ZeroVector, 0.f);
		ASweepSnipeCharacter* Second = Player(Test, FVector(120, 0, 0), 180.f);
		Test.Run(0.5f);
		if (!bSecondShielded)
		{
			DropShield(Second);
		}
		DropShield(First);
		First->GetMelee()->PressMelee();
		Test.Run(Delay);
		Second->GetMelee()->PressMelee();
		Test.Run(0.5f);
		return TPair<bool, bool>(VitalsOf(First)->IsDead(), VitalsOf(Second)->IsDead());
	};
	{
		FTestWorld Test;
		const auto [bFirst, bSecond] = Fight(Test, false, 0.1f);
		TestTrue(TEXT("Neither has a shield: both die"), bFirst && bSecond);
	}
	{
		FTestWorld Test;
		const auto [bFirst, bSecond] = Fight(Test, false, 0.3f);
		TestTrue(TEXT("Too late to answer"), !bFirst && bSecond);
	}
	{
		FTestWorld Test;
		const auto [bFirst, bSecond] = Fight(Test, true, 0.1f);
		TestTrue(TEXT("The one with a shield lives"), bFirst && !bSecond);
	}

	// Both score. A match can't be won on a tie.
	FDuelParams Params;
	Params.KillsToWin = 2;
	FDuelRules Rules(Params);
	Rules.SetPlayerCount(2);
	auto NextRound = [&Rules]()
	{
		for (int32 Step = 0; Step < 5 && Rules.GetPhase() != EDuelPhase::Playing; ++Step)
		{
			Rules.Tick(10.f);
		}
	};
	auto Trade = [&Rules]() { return Rules.OnKill(0, 1) && Rules.OnKill(1, 0, true); };
	NextRound();
	TestTrue(TEXT("Both count"), Trade() && Rules.GetScore(0) == 1 && Rules.GetScore(1) == 1);
	TestTrue(TEXT("Round over"), Rules.GetPhase() == EDuelPhase::RoundOver);
	NextRound();
	TestTrue(TEXT("Both reach the target"), Trade() && Rules.GetScore(0) == 2 && Rules.GetScore(1) == 2);
	TestTrue(TEXT("Nobody wins yet"), Rules.GetPhase() == EDuelPhase::RoundOver && Rules.GetWinner() == INDEX_NONE);
	NextRound();
	TestTrue(TEXT("The next kill decides it"), Rules.OnKill(1, 0) && Rules.GetPhase() == EDuelPhase::MatchOver && Rules.GetWinner() == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeMeleeHandsTest, "SweepSnipe.Melee.Hands", TestFlags)
bool FSweepSnipeMeleeHandsTest::RunTest(const FString& Parameters)
{
	FTestWorld Test;
	ASweepSnipeCharacter* Player = SweepSnipeMeleeTests::Player(Test, FVector::ZeroVector, 0.f);
	USniperRifleComponent* Rifle = Player->GetRifle();
	Test.Run(0.5f);
	Rifle->PressTrigger();
	Test.Run(0.8f);
	const int32 Rounds = Rifle->GetMagazineAmmo();
	TestEqual(TEXT("A round fired"), Rounds, USweepSnipeSettings::Get().MagazineSize - 1);

	Rifle->RequestReload();
	Test.Run(0.3f);
	TestTrue(TEXT("Reloading"), Rifle->IsReloading());
	Player->GetMelee()->PressMelee();
	TestFalse(TEXT("A melee interrupts it"), Rifle->IsReloading());
	Player->GetGrenades()->PressThrow();
	Rifle->PressTrigger();
	Rifle->CycleZoom();
	Rifle->RequestReload();
	Test.Run(0.5f);
	TestFalse(TEXT("No grenade, zoom or reload meanwhile"), Player->GetGrenades()->IsThrowing() || Rifle->IsScoped() || Rifle->IsReloading());
	Test.Run(1.f);
	TestEqual(TEXT("Nor a shot, and the rounds never went in"), Rifle->GetMagazineAmmo(), Rounds);

	Rifle->CycleZoom();
	TestTrue(TEXT("Free again"), Rifle->IsScoped());
	Player->GetMelee()->PressMelee();
	TestFalse(TEXT("A melee leaves the scope"), Rifle->IsScoped());
	Test.Run(1.f);
	Player->GetGrenades()->PressThrow();
	Player->GetMelee()->PressMelee();
	TestFalse(TEXT("Not with a grenade in hand"), Player->GetMelee()->IsAttacking());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeMeleeBotTest, "SweepSnipe.Melee.Bots", TestFlags)
bool FSweepSnipeMeleeBotTest::RunTest(const FString& Parameters)
{
	// Someone standing close in front of a bot gets hit with the rifle, not shot at.
	FTestWorld Test;
	ASweepSnipeCharacter* Victim = Player(Test, FVector(250, 0, 0), 180.f);
	ASweepSnipeCharacter* Character = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, 0, 91), FRotator::ZeroRotator);
	ASweepSnipeBotController* Bot = Test.World->SpawnActor<ASweepSnipeBotController>();
	Bot->SetDifficulty(EBotDifficulty::Normal);
	Bot->Possess(Character);
	const int32 Rounds = Character->GetRifle()->GetMagazineAmmo();
	for (int32 Step = 0; Step < 50 && !VitalsOf(Victim)->IsDead(); ++Step)
	{
		Test.Run(0.1f);
	}
	TestTrue(TEXT("Kills them"), VitalsOf(Victim)->IsDead());
	TestTrue(TEXT("With a melee"), Character->GetMelee()->WasLastHitKill());
	TestEqual(TEXT("Without a shot"), Character->GetRifle()->GetMagazineAmmo(), Rounds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeMeleeBodyTest, "SweepSnipe.Melee.BodyOthersSee", TestFlags)
bool FSweepSnipeMeleeBodyTest::RunTest(const FString& Parameters)
{
	using namespace SweepSnipe::MeleeAnimation;
	for (const float Seconds : { -1.f, 0.f, 0.00001f, KeyedSeconds - 0.00001f, KeyedSeconds, 2.f })
	{
		for (const FPose& Pose : { Evaluate(Seconds, KeyedHitSeconds, KeyedSeconds), EvaluateBody(Seconds, KeyedHitSeconds, KeyedSeconds) })
		{
			TestTrue(TEXT("Starts and ends at rest"), Pose.RifleOffset.IsNearlyZero(0.01) && Pose.RifleTurn.IsNearlyZero(0.01) && FMath::IsNearlyZero(Pose.TorsoTwist, 0.01f));
		}
	}

	FTestWorld Test;
	ASweepSnipeCharacter* Attacker = Player(Test, FVector::ZeroVector, 0.f);
	ASweepSnipeCharacter* Idle = Player(Test, FVector(0, 500, 0), 0.f); // Breathes just the same.
	TArray<UStaticMeshComponent*> Parts;
	Attacker->GetComponents(Parts);
	UStaticMeshComponent* const* Rifle = Parts.FindByPredicate([](const UStaticMeshComponent* Part) { return Part->GetName() == TEXT("WorldRifle"); });
	if (!TestNotNull(TEXT("Rifle"), Rifle))
	{
		return false;
	}
	Test.Run(1.5f);
	auto OnRifle = [&](const TCHAR* Hand) { return (*Rifle)->GetComponentTransform().InverseTransformPosition(Attacker->GetMesh()->GetSocketLocation(Hand)); };
	auto HeadFromIdle = [&]() { return Attacker->GetMesh()->GetSocketLocation(TEXT("head")) - Idle->GetMesh()->GetSocketLocation(TEXT("head")); };
	const FVector Left = OnRifle(TEXT("hand_l"));
	const FVector Right = OnRifle(TEXT("hand_r"));
	const FVector Head = HeadFromIdle();
	const FVector Pointing = (*Rifle)->GetForwardVector();

	Attacker->GetMelee()->PressMelee();
	double Slipped = 0.0, HeadMoved = 0.0, Turned = 0.0;
	for (int32 Frame = 0; Frame < 60; ++Frame)
	{
		Test.Run(1.f / 60.f);
		Slipped = FMath::Max3(Slipped, FVector::Dist(OnRifle(TEXT("hand_l")), Left), FVector::Dist(OnRifle(TEXT("hand_r")), Right));
		HeadMoved = FMath::Max(HeadMoved, FVector::Dist(HeadFromIdle(), Head));
		Turned = FMath::Max(Turned, FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct((*Rifle)->GetForwardVector(), Pointing))));
	}
	AddInfo(FString::Printf(TEXT("MELEE the rifle turns %.0f degrees, hands slip %.1f cm on it, the head moves %.2f cm"), Turned, Slipped, HeadMoved));
	TestTrue(TEXT("The rifle swings round"), Turned > 60.0);
	TestTrue(TEXT("With both hands on it"), Slipped < 8.0);
	TestTrue(TEXT("The head stays put"), HeadMoved < 0.1);
	TestTrue(TEXT("And back to the shoulder"), FVector::DotProduct((*Rifle)->GetForwardVector(), Pointing) > 0.999);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

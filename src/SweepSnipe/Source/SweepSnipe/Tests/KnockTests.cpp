// Copyright Epic Games, Inc. All Rights Reserved.

#include "AIController.h"
#include "Combat/Knock.h"
#include "Combat/SweepSnipeSimSubsystem.h"
#include "Misc/AutomationTest.h"
#include "Player/SweepSnipeCharacter.h"
#include "Settings/SweepSnipeSettings.h"
#include "Tests/TestWorld.h"
#include "Weapons/GrenadeComponent.h"
#include "Weapons/GrenadePickup.h"
#include "Weapons/LauncherPickup.h"
#include "Weapons/MeleeComponent.h"
#include "Weapons/Rocket.h"
#include "Weapons/SniperRifleComponent.h"
#include "Weapons/StickyGrenade.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SweepSnipe;
using namespace SweepSnipeTests;

namespace SweepSnipeKnockTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	const FVector GrenadeAt(0, 0, 9);
	const FVector LauncherAt(0, 0, 16);

	ASweepSnipeCharacter* Player(FTestWorld& Test, const FVector& Feet, const FVector& LookAt)
	{
		ASweepSnipeCharacter* Character = Test.World->SpawnActor<ASweepSnipeCharacter>(Feet + FVector(0, 0, 91), FRotator::ZeroRotator);
		AAIController* Controller = Test.World->SpawnActor<AAIController>();
		Controller->Possess(Character);
		Controller->SetActorTickEnabled(false); // Or it levels the view.
		Test.Run(0.5f);
		Controller->SetControlRotation((LookAt - Character->GetPawnViewLocation()).Rotation());
		return Character;
	}

	template <typename ItemType>
	ItemType* Item(FTestWorld& Test, const FVector& Location)
	{
		return Test.World->SpawnActor<ItemType>(Location, std::is_same_v<ItemType, ALauncherPickup> ? FRotator(0, 0, -90) : FRotator::ZeroRotator);
	}
}

using namespace SweepSnipeKnockTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeKnockMathTest, "SweepSnipe.Knock.Math", TestFlags)
bool FSweepSnipeKnockMathTest::RunTest(const FString& Parameters)
{
	const FVector Flat(3000, 0, 0);
	TestEqual(TEXT("Impulse over mass"), Knock::VelocityFrom(Flat, 10.f, 1000.f, false).X, 300.0);
	TestTrue(TEXT("Heavier is slower"), Knock::VelocityFrom(Flat, 14.f, 1000.f, true).Size() < Knock::VelocityFrom(Flat, 5.f, 1000.f, true).Size());
	TestTrue(TEXT("Never over the limit"), Knock::VelocityFrom(Flat * 100, 1.f, 1000.f, true).Size() <= 1000.01);
	TestTrue(TEXT("Hops off the ground"), Knock::VelocityFrom(FVector(1000, 0, -3000), 10.f, 1000.f, true).Z > 0.0);
	TestTrue(TEXT("But not in the air"), Knock::VelocityFrom(FVector(1000, 0, -3000), 10.f, 1000.f, false).Z < 0.0);
	TestTrue(TEXT("A blast fades"), Knock::BlastImpulse(FVector::ZeroVector, 400.f, 100.f, FVector(100, 0, 0)).Equals(FVector(75, 0, 0), 0.01));
	TestTrue(TEXT("To nothing"), Knock::BlastImpulse(FVector::ZeroVector, 400.f, 100.f, FVector(400, 0, 0)).IsZero());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeKnockRestTest, "SweepSnipe.Knock.Rest", TestFlags)
bool FSweepSnipeKnockRestTest::RunTest(const FString& Parameters)
{
	FTestWorld Test;
	const AGrenadePickup* Grenade = Item<AGrenadePickup>(Test, GrenadeAt);
	const ALauncherPickup* Launcher = Item<ALauncherPickup>(Test, LauncherAt + FVector(0, 500, 0));
	Test.Run(2.f);
	TestTrue(TEXT("A grenade lies where it's put"), Grenade->GetActorLocation().Equals(GrenadeAt, 0.1));
	TestTrue(TEXT("So does a launcher"), Launcher->GetActorLocation().Equals(LauncherAt + FVector(0, 500, 0), 0.1));

	ALauncherPickup* Dropped = ALauncherPickup::Drop(*Test.World, FVector(0, 1500, 91), 30.f, FVector(200, 0, 0), 2);
	Test.Run(0.2f);
	TestTrue(TEXT("A dropped one falls"), Dropped->GetActorLocation().Z < 88.0 && Dropped->GetActorLocation().Z > 25.0);
	Test.Run(2.5f);
	AddInfo(FString::Printf(TEXT("KNOCK dropped launcher came to rest at %s"), *Dropped->GetActorLocation().ToCompactString()));
	TestTrue(TEXT("To the ground, carried along"), Dropped->GetMiddle().Z < 30.0 && Dropped->GetMiddle().Z > 5.0 && Dropped->GetActorLocation().X > 20.0);
	TestTrue(TEXT("And lies still"), Dropped->GetVelocity().Size() < 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeKnockHitsTest, "SweepSnipe.Knock.Hits", TestFlags)
bool FSweepSnipeKnockHitsTest::RunTest(const FString& Parameters)
{
	/** Each in a world of its own: how far a grenade and a launcher are moved along +X, the way of the push. */
	const auto Measure = [this](const TCHAR* Name, double Distance, TFunctionRef<void(FTestWorld&, ASweepSnipeCharacter&, const FVector&)> Hit)
	{
		double Moved[2];
		for (const bool bLauncher : { false, true })
		{
			FTestWorld Test;
			AItemPickup* Pickup = bLauncher ? static_cast<AItemPickup*>(Item<ALauncherPickup>(Test, LauncherAt)) : Item<AGrenadePickup>(Test, GrenadeAt);
			const FVector Start = Pickup->GetActorLocation();
			ASweepSnipeCharacter* Hitter = Player(Test, FVector(-Distance, 0, 0), Pickup->GetMiddle());
			Hit(Test, *Hitter, Pickup->GetMiddle());
			double Highest = 0.0;
			for (int32 Step = 0; Step < 60; ++Step)
			{
				Test.Run(0.1f);
				Highest = FMath::Max(Highest, Pickup->GetActorLocation().Z - Start.Z);
			}
			const FVector Offset = Pickup->GetActorLocation() - Start;
			AddInfo(FString::Printf(TEXT("KNOCK %s moves a %s %s, rising %.0f cm"), Name, bLauncher ? TEXT("launcher") : TEXT("grenade"), *Offset.ToCompactString(), Highest));
			TestTrue(TEXT("Moved the way it was hit"), Offset.X > 15.0 && FMath::Abs(Offset.Y) < Offset.X);
			TestTrue(TEXT("Not out of sight"), Offset.Size() < 2500.0);
			TestTrue(TEXT("Still on the ground"), Pickup->GetMiddle().Z > 3.0 && Pickup->GetMiddle().Z < 40.0);
			TestTrue(TEXT("Still there to take"), Pickup->IsAvailable());
			Moved[bLauncher] = Offset.X;
		}
		TestTrue(TEXT("The launcher is heavier"), Moved[1] < Moved[0]);
	};
	Measure(TEXT("A shot"), 1000.0, [](FTestWorld& Test, ASweepSnipeCharacter& Hitter, const FVector& At)
	{
		// Without the rifle's spread.
		Ballistics::FSweepSurface Surface;
		Surface.Cur.Origin = Hitter.GetPawnViewLocation();
		Surface.Cur.Direction = (At - Surface.Cur.Origin).GetSafeNormal();
		Surface.Prev = Surface.Cur;
		Test.World->GetSubsystem<USweepSnipeSimSubsystem>()->FireAuthoritativeShot(Hitter.GetRifle(), 1, Surface, 0.0);
	});
	Measure(TEXT("Melee"), 120.0, [](FTestWorld&, ASweepSnipeCharacter& Hitter, const FVector&)
	{
		Hitter.GetGrenades()->PickUp(); // Already full, so it isn't taken.
		Hitter.GetMelee()->PressMelee();
	});
	Measure(TEXT("A grenade 2 m away"), 3000.0, [](FTestWorld& Test, ASweepSnipeCharacter& Hitter, const FVector&)
	{
		AStickyGrenade::Throw(*Test.World, &Hitter, FVector(-200, 0, 10), FVector::ZeroVector);
	});
	Measure(TEXT("A rocket 2 m away"), 3000.0, [](FTestWorld& Test, ASweepSnipeCharacter& Hitter, const FVector&)
	{
		ARocket::Launch(*Test.World, &Hitter, FVector(-200, 0, 100), FVector::DownVector);
	});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeKnockRulesTest, "SweepSnipe.Knock.Rules", TestFlags)
bool FSweepSnipeKnockRulesTest::RunTest(const FString& Parameters)
{
	USweepSnipeSettings& Settings = *GetMutableDefault<USweepSnipeSettings>();
	const TGuardValue<float> Return(Settings.PickupReturnSeconds, 3.f);
	FTestWorld Test;
	AGrenadePickup* Covered = Item<AGrenadePickup>(Test, FVector(300, 0, 9));
	AGrenadePickup* Open = Item<AGrenadePickup>(Test, FVector(-300, 0, 9));
	Test.Box(FVector(150, 0, 100), FVector(0.2, 4, 2));
	Test.Run(0.2f);
	Knock::PushFromBlast(*Test.World, FVector(0, 0, 10), 1000.f, Settings.GrenadeBlastImpulse);
	Test.Run(1.f);
	TestTrue(TEXT("Cover protects"), Covered->GetActorLocation().Equals(FVector(300, 0, 9), 0.1));
	TestTrue(TEXT("The other flies"), Open->GetActorLocation().X < -400.0);
	Test.Run(2.5f);
	TestTrue(TEXT("Left alone it goes back"), Open->GetActorLocation().Equals(FVector(-300, 0, 9), 0.1));

	// Taken where it was knocked to, it comes back where it belongs.
	Open->Push(FVector(-3000, 0, 0), Open->GetMiddle());
	Test.Run(1.f);
	ASweepSnipeCharacter* Taker = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, 2000, 91), FRotator::ZeroRotator);
	const TGuardValue<int32> Most(Settings.MaxGrenades, Taker->GetGrenades()->GetCount() + 1);
	Taker->SetActorLocation(Open->GetActorLocation() + FVector(0, 0, 82));
	Test.Run(0.2f);
	TestTrue(TEXT("Taken where it lies"), !Open->IsAvailable() && Taker->GetGrenades()->GetCount() == Settings.MaxGrenades);
	FVector At;
	TestFalse(TEXT("Nothing to hit meanwhile"), Open->IsOnLine(FVector(-300, 0, 100), FVector(-300, 0, -10), At));
	AItemPickup::RestoreAll(*Test.World);
	TestTrue(TEXT("Back in its place"), Open->IsAvailable() && Open->GetActorLocation().Equals(FVector(-300, 0, 9), 0.1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeKnockThrownTest, "SweepSnipe.Knock.ThrownGrenade", TestFlags)
bool FSweepSnipeKnockThrownTest::RunTest(const FString& Parameters)
{
	FTestWorld Test;
	ASweepSnipeCharacter* Thrower = Player(Test, FVector(-3000, 0, 0), FVector::ZeroVector);
	AStickyGrenade* Grenade = AStickyGrenade::Throw(*Test.World, Thrower, FVector(0, 0, 10), FVector::ZeroVector);
	Test.Run(1.f);
	TestTrue(TEXT("At rest"), Grenade->GetPhase() == EGrenadePhase::Resting);
	const FVector Before = Grenade->GetSimPosition();
	Knock::PushAlongPath(*Test.World, { Before + FVector(-1000, 0, 100), Before + FVector(1000, 0, -100) });
	TestTrue(TEXT("Knocked into flight"), Grenade->GetPhase() == EGrenadePhase::Flying);
	Test.Run(1.f);
	TestTrue(TEXT("The way the bullet went"), Grenade->GetSimPosition().X > Before.X + 100.0);
	Test.Run(1.5f);
	TestTrue(TEXT("The fuse burned on"), Grenade->GetPhase() == EGrenadePhase::Exploded);

	ASweepSnipeDummy* Victim = Test.Dummy(FVector(0, 2000, 0));
	Test.Run(0.3f);
	AStickyGrenade* Stuck = AStickyGrenade::Throw(*Test.World, Thrower, FVector(-100, 2000, 100), FVector(1500, 0, 0));
	Test.Run(0.3f);
	if (TestTrue(TEXT("Stuck"), Stuck->GetStuckTarget() == Victim))
	{
		Stuck->Push(FVector(-5000, 0, 0), Stuck->GetSimPosition());
		TestTrue(TEXT("Nothing knocks it off someone"), Stuck->GetStuckTarget() == Victim);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

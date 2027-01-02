// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/DamageSectionsComponent.h"
#include "Combat/GrenadeMath.h"
#include "Combat/Vitals.h"
#include "Combat/VitalsComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Effects/Corpse.h"
#include "Effects/PlasmaSmokeMath.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Player/SweepSnipeCharacter.h"
#include "Player/SweepSnipePlayerController.h"
#include "Range/SweepSnipeDummy.h"
#include "Settings/SweepSnipeSettings.h"
#include "Tests/TestWorld.h"
#include "Weapons/GrenadeComponent.h"
#include "Weapons/GrenadePickup.h"
#include "Weapons/StickyGrenade.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SweepSnipe;
using namespace SweepSnipe::Ballistics;
using namespace SweepSnipe::Grenades;

namespace SweepSnipeGrenadeTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr float Dt = 1.f / 30.f;

	/** Flat ground at Z = 0, for a ball of this radius. */
	auto Ground(float Radius)
	{
		return [Radius](const FVector& From, const FVector& To, FWorldHit& OutHit)
		{
			if (To.Z >= Radius || To.Z >= From.Z)
			{
				return false;
			}
			const double Alpha = FMath::Clamp((From.Z - Radius) / (From.Z - To.Z), 0.0, 1.0);
			OutHit.Location = FMath::Lerp(From, To, Alpha);
			OutHit.Distance = float(FVector::Dist(From, OutHit.Location));
			OutHit.Normal = FVector::UpVector;
			return true;
		};
	}

	FSectionCapsule Post(const FVector& Base, float Radius)
	{
		FSectionCapsule Capsule;
		Capsule.A = Base;
		Capsule.B = Base + FVector(0, 0, 150);
		Capsule.Radius = Radius;
		Capsule.Type = EDamageSection::Body;
		Capsule.TargetIndex = 0;
		return Capsule;
	}

	using SweepSnipeTests::FTestWorld;

	UVitalsComponent* VitalsOf(const AActor* Actor) { return Actor->FindComponentByClass<UVitalsComponent>(); }
}

using namespace SweepSnipeGrenadeTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeGrenadeFlightTest, "SweepSnipe.Grenades.Flight", TestFlags)
bool FSweepSnipeGrenadeFlightTest::RunTest(const FString& Parameters)
{
	const FGrenadeParams Params;
	FGrenadeBody Body;
	Body.Position = FVector(0, 0, 160);
	Body.Velocity = FVector(2000, 0, 200);
	int32 Bounces = 0;
	bool bRested = false;
	float Lowest = 1000.f;
	int32 Ticks = 0;
	for (; Ticks < 300 && !bRested; ++Ticks)
	{
		const FStepResult Result = Step(Body, Dt, Params, {}, Ground(Params.Radius));
		Bounces += Result.Event == EStepEvent::Bounced ? 1 : 0;
		bRested = Result.Event == EStepEvent::Rested;
		Lowest = FMath::Min(Lowest, float(Body.Position.Z));
	}
	TestTrue(TEXT("Bounces a few times"), Bounces >= 2 && Bounces <= 8);
	TestTrue(TEXT("Comes to rest in a few seconds"), bRested && Ticks < 150);
	TestTrue(TEXT("Never sinks into the ground"), Lowest >= Params.Radius - 0.01f);

	bool bBounced = false;
	const FVector Out = Bounce(FVector(1000, 0, -1000), FVector::UpVector, Params, bBounced);
	TestTrue(TEXT("Bounce"), bBounced && Out.Equals(FVector(800, 0, 450), 0.1));
	Bounce(FVector(1000, 0, -30), FVector::UpVector, Params, bBounced);
	TestFalse(TEXT("A gentle touch slides"), bBounced);

	TestTrue(TEXT("Thrown above the aim"), ThrowDirection(FRotator(0, 90, 0), 5.f).Equals(FRotator(5, 90, 0).Vector(), 1.e-4));
	TestTrue(TEXT("Never thrown backwards over the head"), ThrowDirection(FRotator(88, 0, 0), 5.f).X > 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeGrenadeContactTest, "SweepSnipe.Grenades.StickAndMagnetism", TestFlags)
bool FSweepSnipeGrenadeContactTest::RunTest(const FString& Parameters)
{
	FGrenadeParams Params;
	Params.Gravity = 0.f;
	auto NoWorld = [](const FVector&, const FVector&, FWorldHit&) { return false; };
	auto WallAt100 = [&Params](const FVector& From, const FVector& To, FWorldHit& OutHit)
	{
		if (To.X < 100.0 - Params.Radius)
		{
			return false;
		}
		OutHit.Distance = float(100.0 - Params.Radius - From.X);
		OutHit.Location = From + FVector(OutHit.Distance, 0, 0);
		OutHit.Normal = FVector(-1, 0, 0);
		return true;
	};
	const FSectionCapsule Target = Post(FVector(200, 0, 0), 20.f);

	FGrenadeBody Body;
	Body.Position = FVector(0, 0, 100);
	Body.Velocity = FVector(9000, 0, 0);
	FGrenadeBody Direct = Body;
	const FStepResult Hit = Step(Direct, Dt, Params, { Target }, NoWorld);
	TestTrue(TEXT("Sticks even when one tick would carry it through"), Hit.Event == EStepEvent::HitSection && Hit.CapsuleIndex == 0);
	TestTrue(TEXT("Left touching"), FMath::IsNearlyEqual(float(Direct.Position.X), 200.f - 20.f - Params.Radius, 0.1f));

	FGrenadeBody Blocked = Body;
	TestTrue(TEXT("A wall in front wins"), Step(Blocked, Dt, Params, { Target }, WallAt100).Event == EStepEvent::Bounced);

	// Passing 60 cm to the side: misses without magnetism, bends toward the target with it.
	Params.MagnetismRange = 150.f;
	Params.MagnetismDegreesPerSecond = 90.f;
	Body.Velocity = FVector(2000, 0, 0);
	const FVector Bent = Attract(Body, Dt, Params, { Post(FVector(100, 60, 0), 20.f) });
	TestTrue(TEXT("Bends toward the target"), Bent.Y > 0.0);
	TestTrue(TEXT("Keeps its speed"), FMath::IsNearlyEqual(float(Bent.Size()), 2000.f, 0.5f));
	TestTrue(TEXT("By no more than the turn rate"), FMath::RadiansToDegrees(FMath::Atan2(Bent.Y, Bent.X)) <= 3.01);
	TestTrue(TEXT("Ignores targets out of range"), Attract(Body, Dt, Params, { Post(FVector(400, 60, 0), 20.f) }).Equals(Body.Velocity));
	TestTrue(TEXT("Ignores targets it is passing beside"), Attract(Body, Dt, Params, { Post(FVector(20, 60, 0), 20.f) }).Equals(Body.Velocity));
	TestTrue(TEXT("Ignores targets behind"), Attract(Body, Dt, Params, { Post(FVector(-60, 60, 0), 20.f) }).Equals(Body.Velocity));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeGrenadeDamageTest, "SweepSnipe.Grenades.Damage", TestFlags)
bool FSweepSnipeGrenadeDamageTest::RunTest(const FString& Parameters)
{
	const USweepSnipeSettings& Defaults = *GetDefault<USweepSnipeSettings>();
	const FGrenadeParams Params = FGrenadeParams::FromSettings(Defaults);
	TestTrue(TEXT("Kill radius is about 3.96 m"), FMath::IsNearlyEqual(Params.KillRadius, 396.f, 1.f));
	TestTrue(TEXT("Damage radius is about 12.9 m"), FMath::IsNearlyEqual(Params.DamageRadius, 1290.f, 1.f));

	TestTrue(TEXT("Lethal up close"), BlastAt(Params.KillRadius, Params).bLethal);
	const FBlast Middle = BlastAt(0.5f * (Params.KillRadius + Params.DamageRadius), Params);
	TestTrue(TEXT("Half damage half way out"), !Middle.bLethal && FMath::IsNearlyEqual(Middle.Damage, 0.5f * Params.MaxDamage, 0.1f));
	TestEqual(TEXT("Nothing beyond"), BlastAt(Params.DamageRadius, Params).Damage, 0.f);

	FVitals Vitals = FVitals::Full(FVitalsParams());
	const FHitOutcome Outcome = Vitals.Kill();
	TestTrue(TEXT("Kills through a full shield"), Outcome.bKilled && Vitals.IsDead() && !Outcome.bHeadshot);
	TestFalse(TEXT("Only once"), Vitals.Kill().bKilled);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeGrenadeWorldTest, "SweepSnipe.Grenades.InWorld", TestFlags)
bool FSweepSnipeGrenadeWorldTest::RunTest(const FString& Parameters)
{
	{
		// Stuck to a target: follows it, then kills it, and hurts but doesn't kill one further off. Cover protects.
		FTestWorld Test;
		ASweepSnipeDummy* Target = Test.Dummy(FVector(500, 0, 0));
		ASweepSnipeDummy* Hurt = Test.Dummy(FVector(500, 900, 0));
		ASweepSnipeDummy* Covered = Test.Dummy(FVector(500, -350, 0));
		Test.Box(FVector(500, -200, 150), FVector(3, 0.2, 3));
		Test.Run(0.5f);

		AStickyGrenade* Grenade = AStickyGrenade::Throw(*Test.World, nullptr, FVector(0, 0, 130), FVector(2100, 0, 100));
		TWeakObjectPtr<AStickyGrenade> WeakGrenade(Grenade);
		Test.Run(0.5f);
		TestTrue(TEXT("Stuck"), Grenade->GetPhase() == EGrenadePhase::Stuck && Grenade->GetStuckTarget() == Target);

		const FVector Before = Grenade->GetSimPosition() - Target->GetActorLocation();
		Target->SetActorLocation(Target->GetActorLocation() + FVector(100, 100, 0));
		Test.Run(0.1f);
		TestTrue(TEXT("Follows its target"), (Grenade->GetSimPosition() - Target->GetActorLocation()).Equals(Before, 15.0));

		Test.Run(2.f);
		TestFalse(TEXT("Fuse still burning"), VitalsOf(Target)->IsDead());
		Test.Run(0.8f);
		TestTrue(TEXT("Exploded"), Grenade->GetPhase() == EGrenadePhase::Exploded);
		TestTrue(TEXT("Kills who it stuck to"), VitalsOf(Target)->IsDead());
		TestTrue(TEXT("Hurts further out"), !VitalsOf(Hurt)->IsDead() && VitalsOf(Hurt)->GetShieldFraction() < 1.f);
		TestTrue(TEXT("Cover protects"), VitalsOf(Covered)->GetShieldFraction() == 1.f);
		TestTrue(TEXT("Smoke hides what's behind it"), AStickyGrenade::IsSmokeBetween(*Test.World, Grenade->GetActorLocation() - FVector(900, 0, 0), Grenade->GetActorLocation() + FVector(900, 0, 0)));
		TestFalse(TEXT("But not what's beside it"), AStickyGrenade::IsSmokeBetween(*Test.World, Grenade->GetActorLocation() + FVector(-900, 900, 0), Grenade->GetActorLocation() + FVector(900, 900, 0)));
		Test.Run(USweepSnipeSettings::Get().GrenadeSmokeSeconds + 0.2f);
		TestFalse(TEXT("Cleaned up"), WeakGrenade.IsValid());
	}
	{
		// Off a wall and onto the ground: no sticking to the world, and the fuse starts at rest.
		FTestWorld Test;
		Test.Box(FVector(500, 0, 150), FVector(0.2, 10, 3));
		AStickyGrenade* Grenade = AStickyGrenade::Throw(*Test.World, nullptr, FVector(0, 0, 130), FVector(2100, 0, 100));
		Test.Run(0.5f);
		TestTrue(TEXT("Bounced back off the wall"), Grenade->GetPhase() == EGrenadePhase::Flying && Grenade->GetSimPosition().X < 480.0);
		for (int32 Tries = 0; Tries < 50 && Grenade->GetPhase() == EGrenadePhase::Flying; ++Tries)
		{
			Test.Run(0.1f);
		}
		TestTrue(TEXT("Rests on the ground"), Grenade->GetPhase() == EGrenadePhase::Resting && Grenade->GetSimPosition().Z < 7.0);
		Test.Run(3.2f);
		TestTrue(TEXT("Then explodes"), Grenade->GetPhase() == EGrenadePhase::Exploded);
	}
	{
		// Its target dies first: it falls off, and the fuse carries on.
		FTestWorld Test;
		ASweepSnipeDummy* Target = Test.Dummy(FVector(500, 0, 0));
		Test.Run(0.5f);
		AStickyGrenade* Grenade = AStickyGrenade::Throw(*Test.World, nullptr, FVector(0, 0, 130), FVector(2100, 0, 100));
		Test.Run(1.f);
		VitalsOf(Target)->ApplyHit(EDamageSection::Head, 1.f, nullptr, Target->GetActorLocation(), FVector::ForwardVector);
		Test.Run(1.f);
		TestTrue(TEXT("Fell to the ground"), Grenade->GetPhase() != EGrenadePhase::Stuck && Grenade->GetSimPosition().Z < 30.0);
		Test.Run(1.4f);
		TestTrue(TEXT("Exploded on the first fuse"), Grenade->GetPhase() == EGrenadePhase::Exploded);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeCorpseKnockbackTest, "SweepSnipe.Corpses.Knockback", TestFlags)
bool FSweepSnipeCorpseKnockbackTest::RunTest(const FString& Parameters)
{
	// Only a killing blow moves anyone, and a melee attack throws the whole corpse the way it went.
	for (const FVector& Direction : { FVector::ForwardVector, FVector::RightVector, -FVector::ForwardVector })
	{
		FTestWorld Test;
		ASweepSnipeDummy* Target = Test.Dummy(FVector::ZeroVector);
		Test.Run(0.5f);
		const FVector Start = Target->GetActorLocation();
		const FVector HitLocation = Start + FVector(0, 0, 30);

		VitalsOf(Target)->ApplyHit(EDamageSection::Body, 1.f, nullptr, HitLocation, Direction);
		TestFalse(TEXT("Survives a body shot"), VitalsOf(Target)->IsDead());
		TestTrue(TEXT("No push on a survivor"), Target->GetVelocity().IsNearlyZero());
		Test.Run(0.5f);
		TestTrue(TEXT("A survivor stays put"), Target->GetActorLocation().Equals(Start, 0.5));

		VitalsOf(Target)->ApplyMelee(1.f, true, nullptr, HitLocation, Direction, false);
		TActorIterator<ACorpse> Corpse(Test.World);
		if (!TestTrue(TEXT("Leaves a corpse"), VitalsOf(Target)->IsDead() && bool(Corpse)))
		{
			return false;
		}
		const FVector Before = Corpse->GetCenter();
		Test.Run(1.25f);
		const FVector Moved = Corpse->GetCenter() - Before;
		const double Along = FVector::DotProduct(Moved, Direction);
		const double Aside = (Moved - Direction * Along).Size2D();
		AddInfo(FString::Printf(TEXT("Melee along %s: %.0f cm along, %.0f cm aside"), *Direction.ToCompactString(), Along, Aside));
		TestTrue(TEXT("Thrown back a few metres"), Along > 120.0 && Along < 500.0);
		TestTrue(TEXT("Along the blow"), Aside < Along * 0.5);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeCorpseShotPartTest, "SweepSnipe.Corpses.ShotPart", TestFlags)
bool FSweepSnipeCorpseShotPartTest::RunTest(const FString& Parameters)
{
	// A killing bullet throws the part it hit, and the rest only follows.
	struct FCase
	{
		const TCHAR* Section;
		const TCHAR* Bone;
		const TCHAR* Far; // Another part, that hardly moves at first.
	};
	for (const FCase& Case : { FCase{ TEXT("Head"), TEXT("head"), TEXT("pelvis") }, FCase{ TEXT("Torso"), TEXT("spine_04"), TEXT("foot_l") },
		FCase{ TEXT("CalfL"), TEXT("calf_l"), TEXT("head") }, FCase{ TEXT("LowerArmR"), TEXT("lowerarm_r"), TEXT("pelvis") } })
	{
		for (const FVector& Direction : { FVector::ForwardVector, -FVector::ForwardVector, FVector::RightVector })
		{
			FTestWorld Test;
			ASweepSnipeDummy* Target = Test.Dummy(FVector::ZeroVector);
			Test.Run(0.5f);
			const TArray<FDamageSectionDef>& Sections = USweepSnipeSettings::Get().DamageSections;
			const int32 Part = Sections.IndexOfByPredicate([&Case](const FDamageSectionDef& Def) { return Def.Name == Case.Section; });
			if (!TestTrue(TEXT("There's such a section"), Part != INDEX_NONE))
			{
				return false;
			}
			// Well aside, as on a target that moved on since the shooter saw it.
			const FVector HitLocation = Target->GetMesh()->GetSocketLocation(Case.Bone) + FVector(0, 40, 0);
			for (int32 Shots = 0; Shots < 20 && !VitalsOf(Target)->IsDead(); ++Shots)
			{
				VitalsOf(Target)->ApplyHit(Sections[Part].Type, 1.f, nullptr, HitLocation, Direction, false, Part);
			}
			TActorIterator<ACorpse> Corpse(Test.World);
			if (!TestTrue(TEXT("Leaves a corpse"), bool(Corpse)))
			{
				return false;
			}
			const USkeletalMeshComponent* Body = Corpse->FindComponentByClass<USkeletalMeshComponent>();
			const FVector HitStart = Body->GetSocketLocation(Case.Bone), FarStart = Body->GetSocketLocation(Case.Far), Center = Corpse->GetCenter();
			Test.Run(0.1f);
			const double Hit = FVector::DotProduct(Body->GetSocketLocation(Case.Bone) - HitStart, Direction);
			const double Far = FVector::DotProduct(Body->GetSocketLocation(Case.Far) - FarStart, Direction);
			Test.Run(1.15f);
			const double Along = FVector::DotProduct(Corpse->GetCenter() - Center, Direction);
			AddInfo(FString::Printf(TEXT("%s along %s: after 0.1 s it moved %.0f cm and the %s %.0f cm. The body ended up %.0f cm along"),
				Case.Section, *Direction.ToCompactString(), Hit, Case.Far, Far, Along));
			TestTrue(TEXT("The part that was hit is thrown"), Hit > 8.0);
			TestTrue(TEXT("The rest isn't"), FMath::Abs(Far) < Hit * 0.5);
			TestTrue(TEXT("The body falls about where it stood"), FMath::Abs(Along) < 120.0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeCorpseTensionTest, "SweepSnipe.Corpses.Tension", TestFlags)
bool FSweepSnipeCorpseTensionTest::RunTest(const FString& Parameters)
{
	USweepSnipeSettings& Settings = *GetMutableDefault<USweepSnipeSettings>();
	const TGuardValue<float> Restore(Settings.CorpseTensionSeconds, 1.f);

	// How far the back is bent forward and the knees are bent 0.3 s after death (degrees), and how long the muscles held.
	struct FDeath
	{
		double Bend = 0.0;
		double Knees = 0.0;
		float TenseSeconds = 0.f;
	};
	auto Die = [this](EDamageSection Section, const FVector& Direction)
	{
		FDeath Death;
		FTestWorld Test;
		ASweepSnipeDummy* Target = Test.Dummy(FVector::ZeroVector); // Faces along X.
		Test.Run(0.5f);
		for (int32 Shots = 0; Shots < 10 && !VitalsOf(Target)->IsDead(); ++Shots)
		{
			VitalsOf(Target)->ApplyHit(Section, 1.f, nullptr, Target->GetActorLocation() + FVector(0, 0, 30), Direction);
		}
		TActorIterator<ACorpse> Corpse(Test.World);
		if (!TestTrue(TEXT("Leaves a corpse"), bool(Corpse)))
		{
			return Death;
		}
		const USkeletalMeshComponent* Body = Corpse->FindComponentByClass<USkeletalMeshComponent>();
		for (int32 Frame = 1; Frame <= 120; ++Frame)
		{
			Test.Run(1.f / 120.f); // One frame, of a 60th.
			Death.TenseSeconds += Corpse->IsTense() ? 1.f / 60.f : 0.f;
			if (Frame == 18)
			{
				const FVector Low = Body->GetSocketLocation(TEXT("spine_02")) - Body->GetSocketLocation(TEXT("pelvis"));
				const FVector High = Body->GetSocketLocation(TEXT("neck_01")) - Body->GetSocketLocation(TEXT("spine_04"));
				Death.Bend = FMath::RadiansToDegrees(FMath::Atan2(High.X, High.Z) - FMath::Atan2(Low.X, Low.Z));
				for (const TCHAR* Side : { TEXT("l"), TEXT("r") })
				{
					auto Bone = [&](const TCHAR* Name) { return Body->GetSocketLocation(*FString::Printf(TEXT("%s_%s"), Name, Side)); };
					const FVector Thigh = (Bone(TEXT("calf")) - Bone(TEXT("thigh"))).GetSafeNormal();
					const FVector Shin = (Bone(TEXT("foot")) - Bone(TEXT("calf"))).GetSafeNormal();
					Death.Knees += 0.5 * FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(Thigh, Shin)));
				}
			}
		}
		return Death;
	};

	const FDeath Front = Die(EDamageSection::Body, -FVector::ForwardVector);
	const FDeath Back = Die(EDamageSection::Body, FVector::ForwardVector);
	const FDeath Head = Die(EDamageSection::Head, -FVector::ForwardVector);
	const FDeath HeadBack = Die(EDamageSection::Head, FVector::ForwardVector);
	Settings.CorpseTensionSeconds = 0.f;
	const FDeath Limp = Die(EDamageSection::Body, -FVector::ForwardVector);
	AddInfo(FString::Printf(TEXT("Bent forward: %.0f degrees hit from the front, %.0f from behind, %.0f limp. Knees: %.0f, %.0f and %.0f. Tense for %.2f s, %.2f s after a headshot"),
		Front.Bend, Back.Bend, Limp.Bend, Front.Knees, Back.Knees, Limp.Knees, Front.TenseSeconds, Head.TenseSeconds));
	TestTrue(TEXT("A hit from the front folds the body up"), Front.Bend > 20.0);
	TestTrue(TEXT("The knees give way"), Front.Knees > 45.0);
	AddInfo(FString::Printf(TEXT("Headshots: %.0f degrees from the front, %.0f from behind. Knees: %.0f and %.0f"), Head.Bend, HeadBack.Bend, Head.Knees, HeadBack.Knees));
	TestTrue(TEXT("A headshot bends the back after the head"), Head.Bend < HeadBack.Bend - 30.0);
	TestTrue(TEXT("The knees give way then too"), FMath::Min(Head.Knees, HeadBack.Knees) > 45.0);
	TestTrue(TEXT("One from behind arches it"), Back.Bend < Front.Bend - 30.0);
	TestEqual(TEXT("The muscles let go in time"), Front.TenseSeconds, 1.f, 0.05f);
	TestTrue(TEXT("Sooner after a headshot"), Head.TenseSeconds > 0.1f && Head.TenseSeconds < Front.TenseSeconds - 0.1f);
	TestEqual(TEXT("Never tense when that's off"), Limp.TenseSeconds, 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeGrenadeStepTest, "SweepSnipe.Grenades.SteppedOn", TestFlags)
bool FSweepSnipeGrenadeStepTest::RunTest(const FString& Parameters)
{
	FTestWorld Test;
	ASweepSnipeDummy* Walker = Test.Dummy(FVector(1000, 0, 0));
	ASweepSnipeDummy* Bystander = Test.Dummy(FVector(500, 900, 0));
	ASweepSnipeCharacter* Thrower = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(-1000, 0, 91), FRotator::ZeroRotator);
	Test.Run(0.5f);

	// Dropped straight down, so it soon lies still.
	auto Drop = [&Test, Thrower]()
	{
		AStickyGrenade* Grenade = AStickyGrenade::Throw(*Test.World, Thrower, FVector(0, 0, 30), FVector::ZeroVector);
		for (int32 Tries = 0; Tries < 40 && Grenade->GetPhase() == EGrenadePhase::Flying; ++Tries)
		{
			Test.Run(0.05f);
		}
		return Grenade;
	};

	AStickyGrenade* Grenade = Drop();
	TestTrue(TEXT("Lying on the ground"), Grenade->GetPhase() == EGrenadePhase::Resting);
	Test.Run(1.f);
	Walker->SetActorLocation(FVector(60, 0, 91));
	Test.Run(0.1f);
	TestTrue(TEXT("Not to someone just walking by"), Grenade->GetPhase() == EGrenadePhase::Resting);
	Walker->SetActorLocation(FVector(20, 0, 191));
	Test.Run(1.f / 30.f);
	TestTrue(TEXT("Not to someone jumping over it"), Grenade->GetPhase() == EGrenadePhase::Resting);

	Walker->SetActorLocation(FVector(20, 0, 91));
	Test.Run(0.1f);
	TestTrue(TEXT("Sticks to whoever steps on it"), Grenade->GetStuckTarget() == Walker);
	Walker->SetActorLocation(FVector(500, 300, 91));
	Test.Run(0.1f);
	TestTrue(TEXT("Stays above the floor"), Grenade->GetSimPosition().Z > USweepSnipeSettings::Get().GrenadeRadiusCm - 0.5f);
	TestTrue(TEXT("Goes with them"), FVector::Dist2D(Grenade->GetSimPosition(), Walker->GetActorLocation()) < 60.0);
	TestFalse(TEXT("The fuse didn't go off early"), VitalsOf(Walker)->IsDead());
	Test.Run(1.9f);
	TestTrue(TEXT("Nor start again"), Grenade->GetPhase() == EGrenadePhase::Exploded && VitalsOf(Walker)->IsDead());

	TestTrue(TEXT("The floor doesn't shield others from it"), VitalsOf(Bystander)->GetShieldFraction() < 1.f);

	Grenade = Drop();
	Thrower->SetActorLocation(FVector(20, 0, 91));
	Test.Run(0.1f);
	TestTrue(TEXT("Even its thrower"), Grenade->GetStuckTarget() == Thrower);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeGrenadePickupTest, "SweepSnipe.Grenades.Pickup", TestFlags)
bool FSweepSnipeGrenadePickupTest::RunTest(const FString& Parameters)
{
	USweepSnipeSettings& Settings = *GetMutableDefault<USweepSnipeSettings>();
	const TGuardValue<int32> AtSpawn(Settings.GrenadesAtSpawn, 1);
	const TGuardValue<int32> Most(Settings.MaxGrenades, 2);
	const TGuardValue<float> Respawn(Settings.GrenadePickupRespawnSeconds, 2.f);

	FTestWorld Test;
	ASweepSnipeCharacter* Player = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, 0, 91), FRotator::ZeroRotator);
	AGrenadePickup* Pickup = Test.World->SpawnActor<AGrenadePickup>(FVector(300, 0, 9), FRotator::ZeroRotator);
	Test.Run(0.3f);
	TestTrue(TEXT("Out of reach"), Pickup->IsAvailable() && Player->GetGrenades()->GetCount() == 1);

	Player->SetActorLocation(FVector(250, 0, 500));
	Test.Run(0.3f);
	TestTrue(TEXT("Not from above"), Pickup->IsAvailable());

	Player->SetActorLocation(FVector(250, 0, 91));
	Test.Run(0.3f);
	TestTrue(TEXT("Taken"), !Pickup->IsAvailable() && Player->GetGrenades()->GetCount() == 2);
	Test.Run(1.f);
	TestFalse(TEXT("Not back yet"), Pickup->IsAvailable());
	Test.Run(1.5f);
	TestTrue(TEXT("Back, and left alone by a full player"), Pickup->IsAvailable() && Player->GetGrenades()->GetCount() == 2);

	Settings.MaxGrenades = 3;
	VitalsOf(Player)->ApplyBlast(0.f, true, nullptr, FVector::ZeroVector, FVector::UpVector, EWeaponKind::Grenade);
	Test.Run(0.3f);
	TestTrue(TEXT("The dead take nothing"), Pickup->IsAvailable());
	VitalsOf(Player)->ResetVitals();
	Test.Run(0.3f);
	TestTrue(TEXT("Taken with room again, without moving"), !Pickup->IsAvailable() && Player->GetGrenades()->GetCount() == 3);
	AItemPickup::RestoreAll(*Test.World);
	TestTrue(TEXT("A new match puts it back"), Pickup->IsAvailable());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeGrenadeAnnouncedTest, "SweepSnipe.Grenades.StickNotAnnounced", TestFlags)
bool FSweepSnipeGrenadeAnnouncedTest::RunTest(const FString& Parameters)
{
	FTestWorld Test;
	ASweepSnipeCharacter* Thrower = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, 0, 91), FRotator::ZeroRotator);
	ASweepSnipePlayerController* Player = Test.World->SpawnActor<ASweepSnipePlayerController>();
	Player->Player = NewObject<ULocalPlayer>(GEngine); // Someone at this machine.
	Player->Possess(Thrower);
	const ASweepSnipeDummy* Dummy = Test.Dummy(FVector(600, 0, 0));
	Test.Run(0.3f);

	// At rest under the thrower's own feet.
	const AStickyGrenade* Own = AStickyGrenade::Throw(*Test.World, Thrower, Thrower->GetActorLocation() - FVector(0, 0, 80), FVector::ZeroVector);
	for (float Time = 0.f; Time < 2.f && !Own->GetStuckTarget(); Time += 0.1f)
	{
		Test.Run(0.1f);
	}
	TestTrue(TEXT("Stuck to its thrower"), Own->GetStuckTarget() == Thrower);

	const AStickyGrenade* Grenade = AStickyGrenade::Throw(*Test.World, Thrower, FVector(400, 0, 120), FVector(1500, 0, 0));
	for (float Time = 0.f; Time < 0.5f && !Grenade->GetStuckTarget(); Time += 0.1f)
	{
		Test.Run(0.1f);
	}
	TestTrue(TEXT("Stuck to someone else"), Grenade->GetStuckTarget() == Dummy);
	TestFalse(TEXT("Only the kill is announced"), Player->GetLastAnnouncement().IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeGrenadeSmokeTest, "SweepSnipe.Grenades.Smoke", TestFlags)
bool FSweepSnipeGrenadeSmokeTest::RunTest(const FString& Parameters)
{
	using namespace SweepSnipe::PlasmaSmoke;
	constexpr float Radius = 400.f;
	constexpr float Seconds = 2.f;
	FRandomStream Random(7);
	TArray<FPuff> Puffs = BuildExplosion(Radius, Seconds, FLinearColor(0.04f, 0.3f, 1.f), Random);
	Puffs.Add(MakeWisp(FVector3f(10.f, 0.f, 0.f), 6.f, FLinearColor::Blue, 0.5f, Random));

	bool bInside = true;
	bool bBlue = true;
	bool bGone = true;
	float Widest = 0.f;
	for (const FPuff& Puff : Puffs)
	{
		const FBox3f Box = Reach(Puff);
		for (float Time = 0.f; Time < Seconds; Time += 0.05f)
		{
			const FPuffState State = Evaluate(Puff, Time);
			if (State.Opacity > 0.f)
			{
				bInside &= Box.IsInsideOrOn(State.Position + FVector3f(State.Radius)) && Box.IsInsideOrOn(State.Position - FVector3f(State.Radius));
				bBlue &= State.Color.B >= State.Color.G && State.Color.G >= State.Color.R;
				Widest = FMath::Max(Widest, float(State.Position.Size2D()));
			}
		}
		bGone &= Evaluate(Puff, Seconds + 0.6f).Opacity == 0.f;
	}
	TestTrue(TEXT("Never drawn outside its bounds"), bInside);
	TestTrue(TEXT("Blue throughout"), bBlue);
	TestTrue(TEXT("Clears in time"), bGone);
	TestTrue(TEXT("Fills about the radius asked for"), Widest > 0.6f * Radius && Widest < 1.6f * Radius);
	TestEqual(TEXT("Nothing before it's born"), Evaluate(Puffs.Last(), 0.4f).Opacity, 0.f);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

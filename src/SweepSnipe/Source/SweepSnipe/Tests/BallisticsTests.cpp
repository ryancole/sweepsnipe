// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/BallisticsMath.h"
#include "Combat/CombatCues.h"
#include "Combat/ShotSimulation.h"
#include "Combat/Vitals.h"
#include "Effects/ShotTrailMath.h"
#include "Misc/AutomationTest.h"
#include "Settings/SweepSnipeSettings.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SweepSnipe;
using namespace SweepSnipe::Ballistics;

namespace SweepSnipeTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	FSectionCapsule MakeSphere(const FVector& Center, float Radius, int32 Target, EDamageSection Type = EDamageSection::Head)
	{
		FSectionCapsule Capsule;
		Capsule.A = Center;
		Capsule.B = Center;
		Capsule.Radius = Radius;
		Capsule.Type = Type;
		Capsule.TargetIndex = Target;
		return Capsule;
	}

	FSectionCapsule MakeCapsule(const FVector& A, const FVector& B, float Radius, int32 Target, EDamageSection Type = EDamageSection::Body)
	{
		FSectionCapsule Capsule = MakeSphere(A, Radius, Target, Type);
		Capsule.B = B;
		return Capsule;
	}

	FAimSample Aim(const FVector& Origin, float YawDegrees, float PitchDegrees = 0.f)
	{
		FAimSample Sample;
		Sample.Origin = Origin;
		Sample.Direction = FRotator(PitchDegrees, YawDegrees, 0.f).Vector();
		return Sample;
	}

	FSweepSurface Sweep(float FromYaw, float ToYaw, float Range)
	{
		FSweepSurface Surface;
		Surface.Prev = Aim(FVector::ZeroVector, FromYaw);
		Surface.Cur = Aim(FVector::ZeroVector, ToYaw);
		Surface.Range = Range;
		return Surface;
	}

	bool NeverOccluded(const FVector&, const FVector&) { return false; }

	/** Infinite planes as world geometry, capsules as targets, and real vitals per target. */
	class FTestEnvironment : public IShotEnvironment
	{
	public:
		struct FPlane
		{
			FVector Point;
			FVector Normal;
		};

		TArray<FPlane> Planes;
		TArray<FSectionCapsule> Capsules;
		TArray<FVitals> Vitals;
		FVitalsParams Params;

		int32 AddTarget(bool bShielded)
		{
			FVitals Target = FVitals::Full(Params);
			if (!bShielded)
			{
				Target.Shield = 0.f;
			}
			return Vitals.Add(Target);
		}

		virtual bool TraceWorld(const FVector& From, const FVector& To, FWorldHit& OutHit) override
		{
			bool bHit = false;
			const FVector Delta = To - From;
			const float Length = Delta.Size();
			if (Length <= 0.f)
			{
				return false;
			}
			const FVector Dir = Delta / Length;
			float Best = Length;
			for (const FPlane& Plane : Planes)
			{
				const float Denom = FVector::DotProduct(Dir, Plane.Normal);
				if (Denom >= 0.f)
				{
					continue; // Only front faces block.
				}
				const float T = FVector::DotProduct(Plane.Point - From, Plane.Normal) / Denom;
				if (T >= 0.f && T < Best)
				{
					Best = T;
					OutHit.Distance = T;
					OutHit.Location = From + Dir * T;
					OutHit.Normal = Plane.Normal;
					bHit = true;
				}
			}
			return bHit;
		}

		virtual TConstArrayView<FSectionCapsule> GetCapsules() override { return Capsules; }

		virtual FHitOutcome ApplyHit(int32 TargetIndex, EDamageSection Section, float DamageScale, const FVector& Location, const FVector& Direction) override
		{
			return Vitals[TargetIndex].ApplyHit(Section, Params, DamageScale);
		}
	};

	FBallisticsParams TestBallistics()
	{
		// Halo 3 figures at 304.8 cm per wu.
		FBallisticsParams Params;
		Params.HitscanRange = 80.f * 304.8f;
		Params.ProjectileSpeed = 1200.f * 304.8f;
		Params.MaxRange = 500.f * 304.8f;
		Params.RicochetMaxAngleDegrees = 15.f;
		Params.MaxRicochets = 2;
		Params.RicochetSpeedKept = 0.6f;
		return Params;
	}

	int32 CountEvents(const FShotRecord& Record, EShotEventType Type)
	{
		return Record.Events.FilterByPredicate([Type](const FShotEvent& E) { return E.Type == Type; }).Num();
	}
}

using namespace SweepSnipeTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeUnitsTest, "SweepSnipe.Settings.UnitConversion", TestFlags)
bool FSweepSnipeUnitsTest::RunTest(const FString& Parameters)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	USweepSnipeSettings* Fresh = NewObject<USweepSnipeSettings>();
	Fresh->CmPerWorldUnit = 304.8f;
	Fresh->HitscanRangeWU = 80.f;
	Fresh->ProjectileSpeedWU = 1200.f;
	Fresh->SimTickRateHz = 30.f;
	Fresh->FireIntervalSeconds = 0.7f;
	TestNearlyEqual(TEXT("80 wu is 24384 cm"), Fresh->HitscanRangeCm(), 24384.f, 0.01f);
	TestNearlyEqual(TEXT("1200 wu/s is 365760 cm/s"), Fresh->ProjectileSpeedCm(), 365760.f, 0.1f);
	TestNearlyEqual(TEXT("One tick of flight is 40 wu"), Fresh->CmToWu(Fresh->ProjectileSpeedCm() * Fresh->SimTickSeconds()), 40.f, 0.001f);
	TestEqual(TEXT("0.7 s between shots is 21 ticks at 30 Hz"), Fresh->ToTicks(Fresh->FireIntervalSeconds), 21);
	TestTrue(TEXT("Project settings load"), Settings.SimTickRateHz > 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeRayCapsuleTest, "SweepSnipe.Ballistics.RayCapsule", TestFlags)
bool FSweepSnipeRayCapsuleTest::RunTest(const FString& Parameters)
{
	float Distance;
	FVector Normal;
	// Vertical capsule 1000 cm ahead, radius 20: the ray meets its side at 980.
	TestTrue(TEXT("Hits the side"), RayCapsule(FVector::ZeroVector, FVector::ForwardVector, 5000.f, FVector(1000, 0, -50), FVector(1000, 0, 50), 20.f, Distance, Normal));
	TestNearlyEqual(TEXT("Side distance"), Distance, 980.f, 0.01f);
	TestTrue(TEXT("Side normal faces the shooter"), Normal.Equals(FVector(-1, 0, 0), 0.001f));

	// Ray through the end cap of a capsule lying along X.
	TestTrue(TEXT("Hits the cap"), RayCapsule(FVector::ZeroVector, FVector::ForwardVector, 5000.f, FVector(1000, 0, 0), FVector(1200, 0, 0), 20.f, Distance, Normal));
	TestNearlyEqual(TEXT("Cap distance"), Distance, 980.f, 0.01f);

	TestFalse(TEXT("Passes beside it"), RayCapsule(FVector::ZeroVector, FVector::ForwardVector, 5000.f, FVector(1000, 30, -50), FVector(1000, 30, 50), 20.f, Distance, Normal));
	TestFalse(TEXT("Out of range"), RayCapsule(FVector::ZeroVector, FVector::ForwardVector, 900.f, FVector(1000, 0, -50), FVector(1000, 0, 50), 20.f, Distance, Normal));
	TestTrue(TEXT("Sphere"), RayCapsule(FVector::ZeroVector, FVector::ForwardVector, 5000.f, FVector(500, 5, 0), FVector(500, 5, 0), 10.f, Distance, Normal));
	TestNearlyEqual(TEXT("Sphere distance"), Distance, 500.f - FMath::Sqrt(75.f), 0.01f);
	TestTrue(TEXT("Starting inside hits at 0"), RayCapsule(FVector(1000, 0, 0), FVector::ForwardVector, 5000.f, FVector(1000, 0, -50), FVector(1000, 0, 50), 20.f, Distance, Normal) && Distance == 0.f);

	float S, T;
	TestNearlyEqual(TEXT("Crossing segments"), SegmentSegmentDistanceSquared(FVector(-1, 0, 0), FVector(1, 0, 0), FVector(0, -1, 3), FVector(0, 1, 3), S, T), 9.f, 0.0001f);
	TestNearlyEqual(TEXT("Closest at middles"), S, 0.5f, 0.0001f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeSweepGeometryTest, "SweepSnipe.Ballistics.SweepGeometry", TestFlags)
bool FSweepSnipeSweepGeometryTest::RunTest(const FString& Parameters)
{
	const float Range = 80.f * 304.8f;

	// A head 100 m out at yaw 5 degrees: neither tick's aim (0 and 10 degrees) touches it, the surface between them does.
	const FVector HeadCenter = FRotator(0, 5, 0).Vector() * 10000.f;
	const FSectionCapsule Head = MakeSphere(HeadCenter, 11.f, 0);
	{
		float Distance;
		FVector Normal;
		TestFalse(TEXT("Last tick's aim misses"), RayCapsule(FVector::ZeroVector, FRotator(0, 0, 0).Vector(), Range, Head.A, Head.B, Head.Radius, Distance, Normal));
		TestFalse(TEXT("This tick's aim misses"), RayCapsule(FVector::ZeroVector, FRotator(0, 10, 0).Vector(), Range, Head.A, Head.B, Head.Radius, Distance, Normal));
	}
	TOptional<FSectionHit> Hit = SweepCapsule(Sweep(0, 10, Range), Head, NeverOccluded);
	TestTrue(TEXT("The sweep between them hits"), Hit.IsSet());
	if (Hit)
	{
		TestNearlyEqual(TEXT("Reached across the middle of the sweep"), Hit->SweepAlpha, 0.5f, 0.02f);
		TestNearlyEqual(TEXT("At the head's front"), Hit->Distance, 10000.f - 11.f, 1.f);
	}

	// A fast 40 degree sweep still finds a small head at long range (the head subtends ~0.1 degrees).
	const FSectionCapsule FarHead = MakeSphere(FRotator(0, 23.37f, 0).Vector() * 20000.f, 11.f, 0);
	TestTrue(TEXT("Fast sweep finds a thin target"), SweepCapsule(Sweep(0, 40, Range), FarHead, NeverOccluded).IsSet());

	// Sweeping the other way works the same.
	TestTrue(TEXT("Reverse sweep"), SweepCapsule(Sweep(10, 0, Range), Head, NeverOccluded).IsSet());

	// No aim movement: only a direct hit counts.
	TestFalse(TEXT("Still aim misses beside"), SweepCapsule(Sweep(0, 0, Range), Head, NeverOccluded).IsSet());
	TestTrue(TEXT("Still aim hits straight on"), SweepCapsule(Sweep(5, 5, Range), Head, NeverOccluded).IsSet());

	// Outside the swept arc.
	TestFalse(TEXT("Target past the sweep's end"), SweepCapsule(Sweep(0, 4, Range), Head, NeverOccluded).IsSet());

	// Beyond the hitscan range there is no sweep.
	const FSectionCapsule BeyondRange = MakeSphere(FRotator(0, 5, 0).Vector() * (Range + 500.f), 11.f, 0);
	TestFalse(TEXT("No sweep beyond the hitscan range"), SweepCapsule(Sweep(0, 10, Range), BeyondRange, NeverOccluded).IsSet());

	// A moving origin (strafing shooter) sweeps a ruled surface; a target crossed only by that motion still counts.
	FSweepSurface Strafe;
	Strafe.Prev = Aim(FVector(0, -50, 0), 0);
	Strafe.Cur = Aim(FVector(0, 50, 0), 0);
	Strafe.Range = Range;
	TestTrue(TEXT("Strafing sweep"), SweepCapsule(Strafe, MakeSphere(FVector(3000, 0, 0), 5.f, 0), NeverOccluded).IsSet());

	// World geometry hides what is behind it: a wall covering yaw < 6 degrees hides the head at 5.
	auto WallLeft = [](const FVector& From, const FVector& To)
	{
		const FVector Dir = (To - From).GetSafeNormal();
		return Dir.Rotation().Yaw < 6.f && (To - From).Size() > 5000.f;
	};
	TestFalse(TEXT("Occluded crossing misses"), SweepCapsule(Sweep(0, 10, Range), MakeSphere(HeadCenter, 5.f, 0), WallLeft).IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeFirstHitTest, "SweepSnipe.Ballistics.FirstHit", TestFlags)
bool FSweepSnipeFirstHitTest::RunTest(const FString& Parameters)
{
	const float Range = 80.f * 304.8f;
	const FSweepSurface Surface = Sweep(0, 10, Range);

	// Two targets on the sweep: the nearer is first, even if it is only a limb and the far one is a head.
	TArray<FSectionCapsule> Capsules;
	Capsules.Add(MakeSphere(FRotator(0, 8, 0).Vector() * 12000.f, 11.f, 1, EDamageSection::Head));
	Capsules.Add(MakeCapsule(FRotator(0, 3, 0).Vector() * 6000.f - FVector(0, 0, 40), FRotator(0, 3, 0).Vector() * 6000.f + FVector(0, 0, 40), 8.f, 0, EDamageSection::Limb));
	TArray<FSectionHit> Hits = ResolveSweep(Surface, Capsules, Range, NeverOccluded);
	TestEqual(TEXT("Both targets reached"), Hits.Num(), 2);
	if (Hits.Num() == 2)
	{
		TestEqual(TEXT("Nearest first"), Hits[0].TargetIndex, 0);
		TestEqual(TEXT("Nearest is the limb"), Hits[0].Type, EDamageSection::Limb);
	}

	// One target, body in front of head along the shot: the body is reached first. No head priority.
	TArray<FSectionCapsule> OneTarget;
	OneTarget.Add(MakeSphere(FVector(5020, 0, 0), 11.f, 0, EDamageSection::Head));
	OneTarget.Add(MakeCapsule(FVector(5000, 0, -60), FVector(5000, 0, 10), 18.f, 0, EDamageSection::Body));
	Hits = ResolveRay(FVector::ZeroVector, FVector::ForwardVector, Range, OneTarget);
	TestEqual(TEXT("One hit per target"), Hits.Num(), 1);
	if (Hits.Num() == 1)
	{
		TestEqual(TEXT("Body reached first"), Hits[0].Type, EDamageSection::Body);
	}

	// A section beyond the main ray's world hit is not reached.
	Hits = ResolveSweep(Surface, Capsules, 7000.f, NeverOccluded);
	TestEqual(TEXT("Limit cuts later targets"), Hits.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeVitalsTest, "SweepSnipe.Combat.ShieldAndHealth", TestFlags)
bool FSweepSnipeVitalsTest::RunTest(const FString& Parameters)
{
	const FVitalsParams Params; // 70 shield, 45 health, body 60, limb 40, Halo 3 regen.

	FVitals Target = FVitals::Full(Params);
	FHitOutcome First = Target.ApplyHit(EDamageSection::Body, Params);
	TestFalse(TEXT("One body shot doesn't kill"), First.bKilled);
	TestEqual(TEXT("Shield takes damage first"), First.ShieldDamage, 60.f);
	TestEqual(TEXT("Health untouched while shield absorbs"), Target.Health, 45.f);
	FHitOutcome Second = Target.ApplyHit(EDamageSection::Body, Params);
	TestTrue(TEXT("Two body shots kill a full-shield player"), Second.bKilled);
	TestEqual(TEXT("Second shot drains the last 10 shield"), Second.ShieldDamage, 10.f);
	TestEqual(TEXT("Shield at impact of the second shot"), Second.ShieldAtImpact, 10.f);

	Target = FVitals::Full(Params);
	FHitOutcome Head = Target.ApplyHit(EDamageSection::Head, Params);
	TestTrue(TEXT("Headshot kills through full shields"), Head.bKilled && Head.bHeadshot);
	TestEqual(TEXT("Headshot reports the shield it met"), Head.ShieldAtImpact, 70.f);

	Target = FVitals::Full(Params);
	TestTrue(TEXT("Limbs do less than body"), Target.ApplyHit(EDamageSection::Limb, Params).ShieldDamage < Params.BodyDamage);

	// Halopedia's figures (80, 0.5x vs shields) for reference: two body shots don't kill 70/45.
	FVitalsParams Reference = Params;
	Reference.BodyDamage = 80.f;
	Reference.ShieldDamageMultiplier = 0.5f;
	Target = FVitals::Full(Reference);
	Target.ApplyHit(EDamageSection::Body, Reference);
	TestFalse(TEXT("Reference figures need more than two body shots"), Target.ApplyHit(EDamageSection::Body, Reference).bKilled);

	// Regeneration: shield after 5 s at 40/s, health after 10 s at 9/s.
	Target = FVitals::Full(Params);
	Target.ApplyHit(EDamageSection::Body, Params); // 10 shield, 45 health
	Target.ApplyDamage(30.f, Params);              // 0 shield, 25 health
	TestEqual(TEXT("Shield empty"), Target.Shield, 0.f);
	TestEqual(TEXT("Health 25"), Target.Health, 25.f);
	const float Dt = 1.f / 30.f;
	auto Advance = [&](float Seconds) { for (int32 I = 0; I < FMath::RoundToInt(Seconds / Dt); ++I) { Target.Regenerate(Dt, Params); } };
	Advance(4.9f);
	TestEqual(TEXT("No shield regen before 5 s"), Target.Shield, 0.f);
	Advance(0.6f); // t = 5.5
	TestNearlyEqual(TEXT("Shield regen at 40/s after 5 s"), Target.Shield, 20.f, 1.5f);
	TestEqual(TEXT("No health regen before 10 s"), Target.Health, 25.f);
	Target.ApplyDamage(5.f, Params);
	TestEqual(TEXT("Damage resets the delay"), Target.TimeSinceDamage, 0.f);
	Advance(10.5f);
	TestEqual(TEXT("Shield refills to max"), Target.Shield, 70.f);
	TestNearlyEqual(TEXT("Health regen at 9/s after 10 s"), Target.Health, 25.f + 4.5f, 0.5f);
	Advance(5.f);
	TestEqual(TEXT("Health refills to max"), Target.Health, 45.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipePenetrationTest, "SweepSnipe.Ballistics.Penetration", TestFlags)
bool FSweepSnipePenetrationTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("No shield passes"), PassesThrough(0.f, 0, 0));
	TestFalse(TEXT("Any shield stops"), PassesThrough(0.5f, 0, 0));
	TestFalse(TEXT("Limit reached stops"), PassesThrough(0.f, 2, 2));

	const FBallisticsParams Params = TestBallistics();
	auto LineUp = [](FTestEnvironment& Env, bool bFirstShielded, bool bSecondShielded)
	{
		Env.Capsules.Add(MakeCapsule(FVector(3000, 0, -50), FVector(3000, 0, 50), 18.f, Env.AddTarget(bFirstShielded)));
		Env.Capsules.Add(MakeCapsule(FVector(6000, 0, -50), FVector(6000, 0, 50), 18.f, Env.AddTarget(bSecondShielded)));
	};
	FSweepSurface Surface = Sweep(0, 0, Params.HitscanRange);

	{
		FTestEnvironment Env;
		LineUp(Env, false, false);
		FShotRecord Record;
		FireHitscan(Surface, Params, Env, Record);
		TestEqual(TEXT("Unshielded players: both hit"), CountEvents(Record, EShotEventType::SectionHit), 2);
		TestTrue(TEXT("Multi-kill: both dead"), Env.Vitals[0].IsDead() && Env.Vitals[1].IsDead());
	}
	{
		FTestEnvironment Env;
		LineUp(Env, true, false);
		FShotRecord Record;
		const FBulletState Bullet = FireHitscan(Surface, Params, Env, Record);
		TestEqual(TEXT("Shielded player stops the bullet"), CountEvents(Record, EShotEventType::SectionHit), 1);
		TestFalse(TEXT("Bullet is spent"), Bullet.bAlive);
		TestEqual(TEXT("Second player untouched"), Env.Vitals[1].Health, Env.Params.MaxHealth);
	}
	{
		// Same target in the path twice (two capsules): hit only once.
		FTestEnvironment Env;
		const int32 Target = Env.AddTarget(false);
		Env.Capsules.Add(MakeCapsule(FVector(3000, 0, -50), FVector(3000, 0, 50), 18.f, Target));
		Env.Capsules.Add(MakeCapsule(FVector(3100, 0, -50), FVector(3100, 0, 50), 18.f, Target, EDamageSection::Limb));
		FShotRecord Record;
		FireHitscan(Surface, Params, Env, Record);
		TestEqual(TEXT("Each player hit at most once"), CountEvents(Record, EShotEventType::SectionHit), 1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeRicochetTest, "SweepSnipe.Ballistics.Ricochet", TestFlags)
bool FSweepSnipeRicochetTest::RunTest(const FString& Parameters)
{
	const FVector Down10 = FRotator(-10, 0, 0).Vector();
	TestTrue(TEXT("Shallow angle bounces"), ShouldRicochet(Down10, FVector::UpVector, 15.f, 0, 2));
	TestFalse(TEXT("Steep angle stops"), ShouldRicochet(FRotator(-45, 0, 0).Vector(), FVector::UpVector, 15.f, 0, 2));
	TestFalse(TEXT("Bounce limit"), ShouldRicochet(Down10, FVector::UpVector, 15.f, 2, 2));
	TestTrue(TEXT("Reflect mirrors"), Reflect(Down10, FVector::UpVector).Equals(FRotator(10, 0, 0).Vector(), 0.0001f));
	TestNearlyEqual(TEXT("Impact angle"), ImpactAngleDegrees(Down10, FVector::UpVector), 10.f, 0.001f);

	const FBallisticsParams Params = TestBallistics();

	// Shoot down at 5 degrees onto a floor 300 cm below: bounces at ~34 m.
	FTestEnvironment Env;
	Env.Planes.Add({ FVector(0, 0, -300), FVector::UpVector });
	FSweepSurface Surface;
	Surface.Prev = Aim(FVector::ZeroVector, -10, -5);
	Surface.Cur = Aim(FVector::ZeroVector, 0, -5);
	// A target beside the bounced path, inside the angle the shot swept: a bounced bullet doesn't sweep, so it's missed.
	const FVector BouncePoint(300.f / FMath::Tan(FMath::DegreesToRadians(5.f)), 0.f, -300.f);
	const FVector BesideBounce = BouncePoint + FRotator(5, -5, 0).Vector() * 2000.f;
	Env.Capsules.Add(MakeSphere(BesideBounce, 10.f, Env.AddTarget(true)));
	FShotRecord Record;
	FBulletState Bullet = FireHitscan(Surface, Params, Env, Record);
	TestEqual(TEXT("Ricochet in the hitscan segment"), CountEvents(Record, EShotEventType::Ricochet), 1);
	TestTrue(TEXT("Bullet continues after bouncing"), Bullet.bAlive);
	TestTrue(TEXT("Now heading up"), Bullet.Direction.Z > 0.f);
	TestNearlyEqual(TEXT("Lost speed"), Bullet.Speed, Params.ProjectileSpeed * Params.RicochetSpeedKept, 1.f);
	StepProjectile(Bullet, 1.f / 30.f, Params, Env, Record);
	TestEqual(TEXT("Target past the bounce isn't swept"), CountEvents(Record, EShotEventType::SectionHit), 0);

	// Head-on into a wall: stops.
	FTestEnvironment WallEnv;
	WallEnv.Planes.Add({ FVector(2000, 0, 0), FVector(-1, 0, 0) });
	FShotRecord WallRecord;
	Bullet = FireHitscan(Sweep(0, 0, Params.HitscanRange), Params, WallEnv, WallRecord);
	TestFalse(TEXT("Head-on impact stops"), Bullet.bAlive);
	TestEqual(TEXT("World impact recorded"), CountEvents(WallRecord, EShotEventType::WorldImpact), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeProjectileTest, "SweepSnipe.Ballistics.Projectile", TestFlags)
bool FSweepSnipeProjectileTest::RunTest(const FString& Parameters)
{
	const FBallisticsParams Params = TestBallistics();
	const float Dt = 1.f / 30.f;

	// A target at 100 wu straight ahead is past the hitscan range: reached by the projectile on its first tick (40 wu/tick).
	FTestEnvironment Env;
	Env.Capsules.Add(MakeCapsule(FVector(100.f * 304.8f, 0, -50), FVector(100.f * 304.8f, 0, 50), 18.f, Env.AddTarget(true)));
	FShotRecord Record;
	FBulletState Bullet = FireHitscan(Sweep(0, 0, Params.HitscanRange), Params, Env, Record);
	TestEqual(TEXT("Not hit instantly"), CountEvents(Record, EShotEventType::SectionHit), 0);
	TestTrue(TEXT("Projectile continues"), Bullet.bAlive);
	TestNearlyEqual(TEXT("Starts at the end of the hitscan segment"), float(Bullet.Position.X), Params.HitscanRange, 0.1f);
	StepProjectile(Bullet, Dt, Params, Env, Record);
	TestEqual(TEXT("Hit on the next tick"), CountEvents(Record, EShotEventType::SectionHit), 1);

	// Past the hitscan range, sweeping across a target doesn't hit it.
	FTestEnvironment SweepEnv;
	SweepEnv.Capsules.Add(MakeSphere(FRotator(0, 5, 0).Vector() * 100.f * 304.8f, 11.f, SweepEnv.AddTarget(true)));
	FShotRecord SweepRecord;
	Bullet = FireHitscan(Sweep(0, 10, Params.HitscanRange), Params, SweepEnv, SweepRecord);
	for (int32 Tick = 0; Tick < 20 && Bullet.bAlive; ++Tick)
	{
		StepProjectile(Bullet, Dt, Params, SweepEnv, SweepRecord);
	}
	TestEqual(TEXT("No sweep help beyond hitscan range"), CountEvents(SweepRecord, EShotEventType::SectionHit), 0);

	// Expires at max range: 80 wu instantly, then 40 wu per tick => 11 ticks to reach 500 wu.
	FTestEnvironment Empty;
	FShotRecord EmptyRecord;
	Bullet = FireHitscan(Sweep(0, 0, Params.HitscanRange), Params, Empty, EmptyRecord);
	int32 Ticks = 0;
	while (Bullet.bAlive && Ticks < 100)
	{
		StepProjectile(Bullet, Dt, Params, Empty, EmptyRecord);
		++Ticks;
	}
	TestEqual(TEXT("Ticks to max range"), Ticks, 11);
	TestNearlyEqual(TEXT("Travelled max range"), Bullet.DistanceTravelled, Params.MaxRange, 1.f);
	TestEqual(TEXT("Expired"), CountEvents(EmptyRecord, EShotEventType::Expired), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeAudioCuesTest, "SweepSnipe.Combat.AudioCues", TestFlags)
bool FSweepSnipeAudioCuesTest::RunTest(const FString& Parameters)
{
	// Hit cues follow the shield: absorbed, broken, none left; a headshot kill wins over all of them.
	FVitalsParams Params;
	Params.MaxShield = 70.f;
	Params.MaxHealth = 45.f;
	Params.BodyDamage = 60.f;
	Params.LimbDamage = 40.f;
	Params.ShieldDamageMultiplier = 1.f;
	Params.bHeadshotKills = true;

	FVitals Target = FVitals::Full(Params);
	TestTrue(TEXT("Body shot on full shield is a shield hit"), HitCueFor(Target.ApplyHit(EDamageSection::Body, Params)) == EHitCue::ShieldHit);
	TestTrue(TEXT("Shot that empties the shield breaks it"), HitCueFor(Target.ApplyHit(EDamageSection::Limb, Params)) == EHitCue::ShieldBreak);
	TestTrue(TEXT("Shot with no shield left is a body hit"), HitCueFor(Target.ApplyHit(EDamageSection::Limb, Params)) == EHitCue::BodyHit);
	FVitals Fresh = FVitals::Full(Params);
	TestTrue(TEXT("Headshot kill through a full shield"), HitCueFor(Fresh.ApplyHit(EDamageSection::Head, Params)) == EHitCue::Headshot);

	// Near miss: the closest point of the path to the listener, within the radius.
	const TArray<FVector> Path = { FVector(0.f, 0.f, 0.f), FVector(10000.f, 0.f, 0.f), FVector(10000.f, 5000.f, 0.f) };
	FVector Point;
	TestTrue(TEXT("Passes 2 m from the listener"), FindNearMiss(Path, FVector(5000.f, 200.f, 0.f), 250.f, Point));
	TestTrue(TEXT("Crack at the closest point"), Point.Equals(FVector(5000.f, 0.f, 0.f), 0.01f));
	TestFalse(TEXT("Passes 3 m away"), FindNearMiss(Path, FVector(5000.f, 300.f, 0.f), 250.f, Point));
	TestTrue(TEXT("After a ricochet, on the second segment"), FindNearMiss(Path, FVector(10100.f, 2500.f, 0.f), 250.f, Point));
	TestTrue(TEXT("Closest point on the second segment"), Point.Equals(FVector(10000.f, 2500.f, 0.f), 0.01f));

	// Shield cues: the warning repeats while low and stops once recharging; the recharge cue plays once.
	FShieldCueTracker Tracker;
	constexpr float Low = 0.25f;
	constexpr float Interval = 0.5f;
	TestFalse(TEXT("Full shield: no warning"), Tracker.Update(1.f, false, 0.1f, Low, Interval).bWarning);
	TestTrue(TEXT("Dropping low warns at once"), Tracker.Update(0.1f, false, 0.1f, Low, Interval).bWarning);
	TestFalse(TEXT("Not again before the interval"), Tracker.Update(0.1f, false, 0.2f, Low, Interval).bWarning);
	TestTrue(TEXT("Again after the interval"), Tracker.Update(0.1f, false, 0.4f, Low, Interval).bWarning);
	const FShieldCues Rising = Tracker.Update(0.15f, false, 0.1f, Low, Interval);
	TestTrue(TEXT("Recharge starts"), Rising.bRechargeStarted);
	TestFalse(TEXT("No warning while recharging"), Rising.bWarning);
	TestFalse(TEXT("Recharge cue only once"), Tracker.Update(0.3f, false, 0.1f, Low, Interval).bRechargeStarted);
	Tracker.Update(0.2f, false, 0.1f, Low, Interval); // Hit again mid-recharge.
	TestTrue(TEXT("A new recharge after another hit"), Tracker.Update(0.25f, false, 0.1f, Low, Interval).bRechargeStarted);
	Tracker.Update(0.f, true, 0.1f, Low, Interval);
	TestFalse(TEXT("Respawning with a full shield isn't a recharge"), Tracker.Update(1.f, false, 0.1f, Low, Interval).bRechargeStarted);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeShotTrailTest, "SweepSnipe.Effects.ShotTrail", TestFlags)
bool FSweepSnipeShotTrailTest::RunTest(const FString& Parameters)
{
	using namespace SweepSnipe::ShotTrail;

	FParams Params;
	FRandomStream Random(1);
	const FVector Start(1000.f, 0.f, 0.f);
	const TArray<FVector> Path = { Start, Start + FVector(8000.f, 0.f, 0.f), Start + FVector(8000.f, 4000.f, 0.f) };
	const TArray<FTrailPoint> Points = BuildPoints(Path, Params, Random);
	TestEqual(TEXT("One point per spacing over both legs, plus the start"), Points.Num(), 481);

	float LargestFreshOffset = 0.f;
	float LargestDrift = 0.f;
	float MinFade = UE_BIG_NUMBER;
	float MaxFade = 0.f;
	const float FadeStart = Params.HoldSeconds;
	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		const FTrailPoint& Point = Points[Index];
		const FPointState Held = EvaluatePoint(Point, Params, FadeStart);
		const FVector3f OnPath(FMath::Min(Index * Params.SpacingCm, 8000.f), FMath::Max(Index * Params.SpacingCm - 8000.f, 0.f), 0.f);
		LargestFreshOffset = FMath::Max(LargestFreshOffset, Held.Alpha < 1.f ? UE_BIG_NUMBER : (Held.Position - OnPath).Size());
		LargestDrift = FMath::Max(LargestDrift, Point.Drift.Size());
		MinFade = FMath::Min(MinFade, Point.FadeSeconds);
		MaxFade = FMath::Max(MaxFade, Point.FadeSeconds);
	}
	TestTrue(TEXT("Solid and straight until the hold ends"), LargestFreshOffset < 0.1f);
	TestTrue(TEXT("The wind bends it well past its own width"), LargestDrift > 3.f * Params.WidthCm);

	// The same trail with points twice as close: across a bend the drift between neighbours halves, across a break it wouldn't.
	auto LargestDriftStep = [](const TArray<FTrailPoint>& InPoints)
	{
		float Largest = 0.f;
		for (int32 Index = 1; Index < InPoints.Num(); ++Index)
		{
			Largest = FMath::Max(Largest, (InPoints[Index].Drift - InPoints[Index - 1].Drift).Size());
		}
		return Largest;
	};
	FParams FineParams = Params;
	FineParams.SpacingCm *= 0.5f;
	FRandomStream SameRandom(1);
	TestTrue(TEXT("It bends without breaking"), LargestDriftStep(BuildPoints(Path, FineParams, SameRandom)) < 0.6f * LargestDriftStep(Points));

	TestTrue(TEXT("Pinned at the muzzle, the ricochet and the end"), Points[0].Drift.IsNearlyZero() && Points[320].Drift.IsNearlyZero() && Points.Last().Drift.IsNearlyZero());
	TestTrue(TEXT("It fades in patches"), MaxFade > MinFade && MaxFade <= Params.FadeSeconds);
	TestTrue(TEXT("The far end starts fading later"), Points.Last().DelaySeconds > Points[0].DelaySeconds);

	// Growing: 12000 cm of path, with the bullet part of the way along it, and between two points.
	FParams SlowParams = Params;
	SlowParams.EmitSpeedCm = 1000.f;
	SlowParams.StartSeconds = 0.5f;
	const TArray<FTrailPoint> SlowPoints = BuildPoints(Path, SlowParams, Random);
	TArray<FPointState> Laid;
	EvaluateTrail(SlowPoints, SlowParams, 0.4f, Laid);
	TestTrue(TEXT("No smoke before the bullet is at the start"), Laid.IsEmpty());
	EvaluateTrail(SlowPoints, SlowParams, 0.81f, Laid);
	TestEqual(TEXT("Smoke as far as the last point passed, and a tip"), Laid.Num(), 14);
	TestTrue(TEXT("It ends right at the bullet"), Laid.Num() > 0 && Laid.Last().Position.Equals(FVector3f(310.f, 0.f, 0.f), 0.1f));
	EvaluateTrail(SlowPoints, SlowParams, 12.6f, Laid);
	TestEqual(TEXT("All of it once the bullet has landed"), Laid.Num(), SlowPoints.Num());

	// Soft ends.
	SlowParams.TipCm = 60.f;
	SlowParams.StartCm = 50.f;
	const TArray<FTrailPoint> SoftPoints = BuildPoints(Path, SlowParams, Random);
	EvaluateTrail(SoftPoints, SlowParams, 0.81f, Laid);
	float LargestStep = 0.f;
	float Thickest = 0.f;
	for (int32 Index = 0; Index < Laid.Num(); ++Index)
	{
		LargestStep = Index > 0 ? FMath::Max(LargestStep, FMath::Abs(Laid[Index].Alpha - Laid[Index - 1].Alpha)) : 0.f;
		Thickest = FMath::Max(Thickest, Laid[Index].Alpha);
	}
	TestTrue(TEXT("It starts and ends in nothing"), Laid.Num() > 0 && Laid[0].Alpha < 0.001f && Laid.Last().Alpha < 0.001f);
	TestTrue(TEXT("The tip is still right at the bullet"), Laid.Num() > 0 && Laid.Last().Position.Equals(FVector3f(310.f, 0.f, 0.f), 0.1f));
	TestTrue(TEXT("Solid between, with no sudden steps"), Thickest > 0.999f && LargestStep < 0.35f);
	EvaluateTrail(SoftPoints, SlowParams, 12.6f, Laid);
	TestTrue(TEXT("Its end fills in once the bullet has gone"), Laid.Num() > 0 && Laid.Last().Alpha > 0.999f);

	// Stopped short, between two points.
	TArray<FTrailPoint> Stopped = Points;
	EndPointsAt(Stopped, 5010.f);
	TestTrue(TEXT("It ends where the bullet stopped"), Stopped.Num() == 202 && Stopped.Last().Position.Equals(FVector3f(5010.f, 0.f, 0.f), 0.1f));
	TestTrue(TEXT("Pinned there, and as it was further back"), Stopped.Last().Drift.IsNearlyZero() && Stopped[100].Drift.Equals(Points[100].Drift));
	EndPointsAt(Stopped, 6000.f);
	TestEqual(TEXT("Stopping past its end changes nothing"), Stopped.Num(), 202);

	FTrailPoint Point;
	Point.Drift = FVector3f(0.f, 0.f, 10.f);
	Point.HalfWidth = 1.f;
	Point.FadeSeconds = Params.FadeSeconds;
	const FPointState Middle = EvaluatePoint(Point, Params, FadeStart + 0.5f * Params.FadeSeconds);
	TestTrue(TEXT("Midway it's both fading and bending"), Middle.Alpha > 0.f && Middle.Alpha < 1.f && Middle.Position.Z > 1.f && Middle.Position.Z < 10.f);
	const FPointState End = EvaluatePoint(Point, Params, FadeStart + Params.FadeSeconds);
	TestNearlyEqual(TEXT("Gone at the end"), End.Alpha, 0.f, 0.001f);
	TestNearlyEqual(TEXT("Fully bent at the end"), End.Position.Z, 10.f, 0.001f);
	TestNearlyEqual(TEXT("Gone by the trail's duration"), TrailDuration(MakeArrayView(&Point, 1), Params), FadeStart + Params.FadeSeconds, 0.001f);

	TestEqual(TEXT("Sharp up close"), LodSoftness(100.f, 2500.f), 0.f);
	TestTrue(TEXT("Softer in steps with distance"), LodSoftness(3000.f, 2500.f) < LodSoftness(6000.f, 2500.f));
	TestEqual(TEXT("Softest far away"), LodSoftness(100000.f, 2500.f), 1.f);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

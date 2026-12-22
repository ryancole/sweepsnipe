// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Combat/ShotSimulation.h"

class USweepSnipeSettings;

/**
 * How a sticky grenade flies, bounces, sticks and hurts, independent of UWorld so it can be tested alone.
 * Distances are centimetres.
 */
namespace SweepSnipe::Grenades
{
	struct FGrenadeParams
	{
		float Radius = 6.f;
		float Gravity = 980.f;
		/** Fraction of the speed into a surface that comes back out. */
		float Bounciness = 0.45f;
		/** Fraction of the speed along a surface lost each time (or each tick, sliding) it's touched. */
		float Friction = 0.2f;
		float MagnetismRange = 0.f;
		float MagnetismDegreesPerSecond = 0.f;
		float KillRadius = 0.f;
		float DamageRadius = 0.f;
		float MaxDamage = 0.f;

		SWEEPSNIPE_API static FGrenadeParams FromSettings(const USweepSnipeSettings& Settings);
	};

	struct FGrenadeBody
	{
		FVector Position = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
	};

	enum class EStepEvent : uint8
	{
		None,
		/** Bounced off world geometry (sliding along it doesn't count). */
		Bounced,
		/** Came to a stop on the ground. */
		Rested,
		/** Reached a damage section; the body is left where it touched, with the velocity it had. */
		HitSection,
	};

	struct FStepResult
	{
		EStepEvent Event = EStepEvent::None;
		/** For HitSection: index into the capsules passed in. */
		int32 CapsuleIndex = INDEX_NONE;
	};

	/** First world geometry a ball the size of the grenade meets on From -> To. Location is the ball's centre at contact. */
	using FSweepWorldFn = TFunctionRef<bool(const FVector& From, const FVector& To, Ballistics::FWorldHit& OutHit)>;

	/** Advance one simulation tick. Capsules are the sections it can stick to. */
	SWEEPSNIPE_API FStepResult Step(FGrenadeBody& Body, float DeltaSeconds, const FGrenadeParams& Params, TConstArrayView<Ballistics::FSectionCapsule> Capsules, FSweepWorldFn SweepWorld);

	/** Velocity turned toward the nearest section that is in magnetism range and roughly ahead. Speed is unchanged. */
	SWEEPSNIPE_API FVector Attract(const FGrenadeBody& Body, float DeltaSeconds, const FGrenadeParams& Params, TConstArrayView<Ballistics::FSectionCapsule> Capsules);

	/** Velocity after touching a surface. */
	SWEEPSNIPE_API FVector Bounce(const FVector& Velocity, const FVector& Normal, const FGrenadeParams& Params, bool& bOutBounced);

	/** A thrower's aim, tilted up by PitchDegrees but never past straight up. */
	SWEEPSNIPE_API FVector ThrowDirection(const FRotator& Aim, float PitchDegrees);

	/** Distance from a point to the surface of a capsule; 0 inside. */
	SWEEPSNIPE_API float DistanceToCapsule(const FVector& Point, const Ballistics::FSectionCapsule& Capsule);

	/** Where a grenade of this radius touches a capsule, on the side it's already on. */
	SWEEPSNIPE_API FVector AgainstCapsule(const FVector& Point, float Radius, const Ballistics::FSectionCapsule& Capsule);

	struct FBlast
	{
		/** Kills whatever the shield and health. */
		bool bLethal = false;
		float Damage = 0.f;
	};

	/** What the explosion does at a distance: lethal inside the kill radius, then falling linearly to nothing at the damage radius. */
	SWEEPSNIPE_API FBlast BlastAt(float Distance, const FGrenadeParams& Params);
}

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Combat/GrenadeMath.h"
#include "Combat/ShotSimulation.h"

class USweepSnipeSettings;

/** How a rocket flies, is knocked off course and hurts, independent of UWorld so it can be tested alone. Distances are centimetres. */
namespace SweepSnipe::Rockets
{
	struct FRocketParams
	{
		float Radius = 5.f;
		float StartSpeed = 0.f;
		/** Speeds up by this much per second until it's going at TopSpeed. */
		float Acceleration = 0.f;
		float TopSpeed = 0.f;
		/** Downward acceleration while the motor holds it up, and once it's tumbling. */
		float Gravity = 0.f;
		float TumbleGravity = 980.f;
		float MaxRange = 0.f;
		float BlastRadius = 0.f;
		float MaxDamage = 0.f;
		float EdgeDamage = 0.f;
		/** Speed that an explosion right next to it adds, falling to nothing at the edge of the explosion. */
		float KnockSpeed = 0.f;

		SWEEPSNIPE_API static FRocketParams FromSettings(const USweepSnipeSettings& Settings);
	};

	struct FRocketBody
	{
		FVector Position = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		float DistanceTravelled = 0.f;
		/** Knocked off course: its motor no longer pushes it, and it just falls. */
		bool bTumbling = false;
	};

	enum class EStepEvent : uint8
	{
		None,
		/** Reached something; the body is left touching it. */
		HitWorld,
		HitSection,
		/** Went as far as it goes. */
		Expired,
	};

	/** Advance one simulation tick. Capsules are the sections it can hit. */
	SWEEPSNIPE_API EStepEvent Step(FRocketBody& Body, float DeltaSeconds, const FRocketParams& Params, TConstArrayView<Ballistics::FSectionCapsule> Capsules, Grenades::FSweepWorldFn SweepWorld);

	/** Knocked away by an explosion. False if that was too far off to do anything. */
	SWEEPSNIPE_API bool Knock(FRocketBody& Body, const FVector& Center, float ExplosionRadius, const FRocketParams& Params);

	/** What the explosion does at a distance: falling linearly from the most to the least at the edge, then nothing. */
	SWEEPSNIPE_API Grenades::FBlast BlastAt(float Distance, const FRocketParams& Params);

	/** How long a rocket takes to fly this far, for leading a target. */
	SWEEPSNIPE_API float FlightSeconds(float Distance, const FRocketParams& Params);
}

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Combat/BallisticsMath.h"

/**
 * What shots, explosions and melee do to things lying about: pickups, and thrown grenades that aren't stuck to anyone.
 * Impulses are kg cm/s, so the same blow moves a launcher less than a grenade. Server only; the dropped rifles that each
 * client simulates for itself are ACorpse's.
 */
namespace SweepSnipe::Knock
{
	/**
	 * Speed an impulse gives something, MaxSpeed at most. Something on the ground can't be driven into it: it hops along
	 * instead, or friction would stop it at once.
	 */
	SWEEPSNIPE_API FVector VelocityFrom(const FVector& Impulse, float MassKg, float MaxSpeed, bool bOnGround);

	/** An explosion's push on something at Point: Strength in the middle, falling evenly to nothing at Radius. */
	SWEEPSNIPE_API FVector BlastImpulse(const FVector& Center, float Radius, float Strength, const FVector& Point);

	/** Everything a bullet flies through on this path. The bullet carries on. */
	SWEEPSNIPE_API void PushAlongPath(UWorld& World, TConstArrayView<FVector> Path);

	/** Everything within Radius that the world doesn't shield. */
	SWEEPSNIPE_API void PushFromBlast(UWorld& World, const FVector& Center, float Radius, float Strength);

	/** Everything a melee blow that hit nobody reaches. */
	SWEEPSNIPE_API void PushFromMelee(UWorld& World, const Ballistics::FAimSample& View);
}

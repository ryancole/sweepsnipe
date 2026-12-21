// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Combat/Vitals.h"

/** When combat audio cues fire. Pure logic, no engine objects, so it can be unit tested. */
namespace SweepSnipe
{
	/** What a hit sounds like. */
	enum class EHitCue : uint8
	{
		ShieldHit,
		ShieldBreak,
		BodyHit,
		Headshot,
	};

	/** The cue for a hit: a headshot kill, a shield taking it or going down, or a hit on a target with no shield. */
	SWEEPSNIPE_API EHitCue HitCueFor(const FHitOutcome& Outcome);

	/**
	 * Whether a bullet's path passes within Radius of the listener. OutPoint is the closest point on the path, where
	 * the crack should play.
	 */
	SWEEPSNIPE_API bool FindNearMiss(TConstArrayView<FVector> Path, const FVector& Listener, float Radius, FVector& OutPoint);

	struct FShieldCues
	{
		bool bWarning = false;
		bool bRechargeStarted = false;
	};

	/**
	 * Follows the local player's (replicated) shield and says when to play the low-shield warning, which repeats every
	 * Interval while the shield is below LowFraction and not recharging, and the recharge sound, once each time the
	 * shield starts going back up.
	 */
	struct SWEEPSNIPE_API FShieldCueTracker
	{
		FShieldCues Update(float ShieldFraction, bool bDead, float DeltaSeconds, float LowFraction, float Interval);

	private:
		float LastFraction = -1.f;
		float WarningTimer = 0.f;
		bool bRecharging = false;
	};
}

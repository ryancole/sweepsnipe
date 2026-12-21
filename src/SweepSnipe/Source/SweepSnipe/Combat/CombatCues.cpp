// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/CombatCues.h"

namespace SweepSnipe
{
	EHitCue HitCueFor(const FHitOutcome& Outcome)
	{
		if (Outcome.bHeadshot && Outcome.bKilled)
		{
			return EHitCue::Headshot;
		}
		if (Outcome.ShieldAtImpact > 0.f)
		{
			return Outcome.ShieldAtImpact - Outcome.ShieldDamage <= 0.f ? EHitCue::ShieldBreak : EHitCue::ShieldHit;
		}
		return EHitCue::BodyHit;
	}

	bool FindNearMiss(TConstArrayView<FVector> Path, const FVector& Listener, float Radius, FVector& OutPoint)
	{
		float BestDistanceSquared = FMath::Square(Radius);
		bool bFound = false;
		for (int32 Index = 0; Index + 1 < Path.Num(); ++Index)
		{
			const FVector Closest = FMath::ClosestPointOnSegment(Listener, Path[Index], Path[Index + 1]);
			const float DistanceSquared = FVector::DistSquared(Closest, Listener);
			if (DistanceSquared <= BestDistanceSquared)
			{
				BestDistanceSquared = DistanceSquared;
				OutPoint = Closest;
				bFound = true;
			}
		}
		return bFound;
	}

	FShieldCues FShieldCueTracker::Update(float ShieldFraction, bool bDead, float DeltaSeconds, float LowFraction, float Interval)
	{
		constexpr float Epsilon = 1.e-4f;
		FShieldCues Cues;
		if (bDead)
		{
			// Start over after respawning, so a full shield coming back doesn't count as a recharge.
			*this = FShieldCueTracker();
			return Cues;
		}

		if (LastFraction >= 0.f)
		{
			if (ShieldFraction > LastFraction + Epsilon)
			{
				if (!bRecharging)
				{
					bRecharging = true;
					Cues.bRechargeStarted = true;
				}
			}
			else if (ShieldFraction < LastFraction - Epsilon)
			{
				bRecharging = false;
			}
		}
		if (ShieldFraction >= 1.f - Epsilon)
		{
			bRecharging = false;
		}
		LastFraction = ShieldFraction;

		if (ShieldFraction < LowFraction && !bRecharging)
		{
			WarningTimer -= DeltaSeconds;
			if (WarningTimer <= 0.f)
			{
				Cues.bWarning = true;
				WarningTimer = Interval;
			}
		}
		else
		{
			WarningTimer = 0.f;
		}
		return Cues;
	}
}

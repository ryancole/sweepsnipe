// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Settings/SweepSnipeSettings.h"

namespace SweepSnipe
{
	/** Tuning for shields, health and damage, copied from USweepSnipeSettings so the rules can be tested alone. */
	struct FVitalsParams
	{
		float MaxShield = 70.f;
		float MaxHealth = 45.f;
		float ShieldRegenDelay = 5.f;
		float ShieldRegenRate = 40.f;
		float HealthRegenDelay = 10.f;
		float HealthRegenRate = 9.f;
		float BodyDamage = 60.f;
		float LimbDamage = 40.f;
		float ShieldDamageMultiplier = 1.f;
		bool bHeadshotKills = true;

		SWEEPSNIPE_API static FVitalsParams FromSettings(const USweepSnipeSettings& Settings);
	};

	/** What one hit did. */
	struct FHitOutcome
	{
		/** Shield the target had when the bullet arrived; any shield stops the bullet. */
		float ShieldAtImpact = 0.f;
		float ShieldDamage = 0.f;
		float HealthDamage = 0.f;
		bool bKilled = false;
		bool bHeadshot = false;
	};

	/** A regenerating shield over hidden health. Runs on the server. */
	struct FVitals
	{
		float Shield = 0.f;
		float Health = 0.f;
		/** Seconds since damage was last taken. */
		float TimeSinceDamage = 1000.f;

		SWEEPSNIPE_API static FVitals Full(const FVitalsParams& Params);

		bool IsDead() const { return Health <= 0.f; }

		/** Damage drains shield first, then health. Headshots kill through shields. DamageScale covers penetration loss. */
		SWEEPSNIPE_API FHitOutcome ApplyHit(EDamageSection Section, const FVitalsParams& Params, float DamageScale = 1.f);

		/** Dead at once, through any shield. */
		SWEEPSNIPE_API FHitOutcome Kill();

		/** Raw damage (before the shield multiplier) through shield then health. */
		SWEEPSNIPE_API FHitOutcome ApplyDamage(float Damage, const FVitalsParams& Params);

		/** Advance time: each of shield and health refills after its own delay since the last damage. */
		SWEEPSNIPE_API void Regenerate(float DeltaSeconds, const FVitalsParams& Params);
	};
}

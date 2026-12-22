// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/Vitals.h"

namespace SweepSnipe
{
	FVitalsParams FVitalsParams::FromSettings(const USweepSnipeSettings& Settings)
	{
		FVitalsParams Params;
		Params.MaxShield = Settings.MaxShield;
		Params.MaxHealth = Settings.MaxHealth;
		Params.ShieldRegenDelay = Settings.ShieldRegenDelaySeconds;
		Params.ShieldRegenRate = Settings.ShieldRegenRate;
		Params.HealthRegenDelay = Settings.HealthRegenDelaySeconds;
		Params.HealthRegenRate = Settings.HealthRegenRate;
		Params.BodyDamage = Settings.BodyDamage;
		Params.LimbDamage = Settings.LimbDamage;
		Params.ShieldDamageMultiplier = Settings.ShieldDamageMultiplier;
		Params.bHeadshotKills = Settings.bHeadshotKills;
		return Params;
	}

	FVitals FVitals::Full(const FVitalsParams& Params)
	{
		FVitals Vitals;
		Vitals.Shield = Params.MaxShield;
		Vitals.Health = Params.MaxHealth;
		return Vitals;
	}

	FHitOutcome FVitals::ApplyHit(EDamageSection Section, const FVitalsParams& Params, float DamageScale)
	{
		if (IsDead())
		{
			FHitOutcome Outcome;
			Outcome.ShieldAtImpact = Shield;
			return Outcome;
		}

		if (Section == EDamageSection::Head && Params.bHeadshotKills)
		{
			FHitOutcome Outcome = Kill();
			Outcome.bHeadshot = true;
			return Outcome;
		}

		const float Damage = (Section == EDamageSection::Limb ? Params.LimbDamage : Params.BodyDamage) * DamageScale;
		FHitOutcome Outcome = ApplyDamage(Damage, Params);
		Outcome.bHeadshot = Section == EDamageSection::Head;
		return Outcome;
	}

	FHitOutcome FVitals::Kill()
	{
		FHitOutcome Outcome;
		Outcome.ShieldAtImpact = Shield;
		if (IsDead())
		{
			return Outcome;
		}
		Outcome.ShieldDamage = Shield;
		Outcome.HealthDamage = Health;
		Outcome.bKilled = true;
		Shield = 0.f;
		Health = 0.f;
		TimeSinceDamage = 0.f;
		return Outcome;
	}

	FHitOutcome FVitals::ApplyDamage(float Damage, const FVitalsParams& Params)
	{
		FHitOutcome Outcome;
		Outcome.ShieldAtImpact = Shield;
		if (IsDead() || Damage <= 0.f)
		{
			return Outcome;
		}

		TimeSinceDamage = 0.f;

		// Shield takes damage scaled by its multiplier; whatever it can't absorb carries over to health unscaled.
		float Remaining = Damage;
		if (Shield > 0.f)
		{
			const float Multiplier = FMath::Max(Params.ShieldDamageMultiplier, UE_SMALL_NUMBER);
			const float ShieldDamage = FMath::Min(Shield, Remaining * Multiplier);
			Shield -= ShieldDamage;
			Remaining -= ShieldDamage / Multiplier;
			Outcome.ShieldDamage = ShieldDamage;
		}

		if (Remaining > UE_KINDA_SMALL_NUMBER)
		{
			const float HealthDamage = FMath::Min(Health, Remaining);
			Health -= HealthDamage;
			Outcome.HealthDamage = HealthDamage;
		}

		Outcome.bKilled = IsDead();
		return Outcome;
	}

	void FVitals::Regenerate(float DeltaSeconds, const FVitalsParams& Params)
	{
		if (IsDead() || DeltaSeconds <= 0.f)
		{
			return;
		}

		const float Before = TimeSinceDamage;
		const float After = Before + DeltaSeconds;
		// Capped well past any delay so the value stays precise.
		TimeSinceDamage = FMath::Min(After, 1000.f);

		// Only the part of this step that lies past each delay counts toward regeneration.
		auto TimePastDelay = [Before, After](float Delay)
		{
			return FMath::Max(0.f, After - FMath::Max(Before, Delay));
		};

		Shield = FMath::Min(Params.MaxShield, Shield + Params.ShieldRegenRate * TimePastDelay(Params.ShieldRegenDelay));
		Health = FMath::Min(Params.MaxHealth, Health + Params.HealthRegenRate * TimePastDelay(Params.HealthRegenDelay));
	}
}

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/ShotSimulation.h"
#include "Settings/SweepSnipeSettings.h"

namespace SweepSnipe::Ballistics
{
	namespace
	{
		/** Lift a bounced bullet off the surface so the next trace doesn't start inside it. */
		constexpr float RicochetSurfaceOffset = 0.5f;
		/** Guard against a bullet bouncing forever inside one tick. */
		constexpr int32 MaxSegmentsPerTick = 8;

		/**
		 * Apply a section hit. Returns true when the bullet keeps going (target had no shield and the limit allows it).
		 */
		bool HandleSectionHit(const FSectionHit& Hit, bool bHitscan, const FBallisticsParams& Params, IShotEnvironment& Env, FBulletState& Bullet, FShotRecord& Record)
		{
			const FHitOutcome Outcome = Env.ApplyHit(Hit.TargetIndex, Hit.Type, Bullet.DamageScale, Hit.Location, Bullet.Direction);
			Bullet.HitTargets.Add(Hit.TargetIndex);
			const bool bPasses = PassesThrough(Outcome.ShieldAtImpact, Bullet.Penetrations, Params.MaxPenetrations);

			FShotEvent& Event = Record.Events.AddDefaulted_GetRef();
			Event.Type = EShotEventType::SectionHit;
			Event.Location = Hit.Location;
			Event.Normal = Hit.Normal;
			Event.TargetIndex = Hit.TargetIndex;
			Event.CapsuleIndex = Hit.CapsuleIndex;
			Event.Section = Hit.Type;
			Event.bKilled = Outcome.bKilled;
			Event.bPassedThrough = bPasses;
			Event.bHitscan = bHitscan;

			if (bPasses)
			{
				++Bullet.Penetrations;
				Bullet.DamageScale *= 1.f - Params.PenetrationDamageLoss;
			}
			return bPasses;
		}

		void HandleWorldHit(const FWorldHit& Hit, bool bHitscan, const FBallisticsParams& Params, FBulletState& Bullet, FShotRecord& Record)
		{
			FShotEvent& Event = Record.Events.AddDefaulted_GetRef();
			Event.Location = Hit.Location;
			Event.Normal = Hit.Normal;
			Event.bHitscan = bHitscan;

			if (ShouldRicochet(Bullet.Direction, Hit.Normal, Params.RicochetMaxAngleDegrees, Bullet.Ricochets, Params.MaxRicochets))
			{
				Event.Type = EShotEventType::Ricochet;
				++Bullet.Ricochets;
				Bullet.Direction = Reflect(Bullet.Direction, Hit.Normal);
				Bullet.Speed *= Params.RicochetSpeedKept;
				Bullet.Position = Hit.Location + Hit.Normal * RicochetSurfaceOffset;
				Bullet.bAlive = Bullet.Speed > UE_KINDA_SMALL_NUMBER;
			}
			else
			{
				Event.Type = EShotEventType::WorldImpact;
				Bullet.Position = Hit.Location;
				Bullet.bAlive = false;
			}
		}

		void Expire(FBulletState& Bullet, FShotRecord& Record)
		{
			FShotEvent& Event = Record.Events.AddDefaulted_GetRef();
			Event.Type = EShotEventType::Expired;
			Event.Location = Bullet.Position;
			Bullet.bAlive = false;
		}

		bool ContainsTarget(const FBulletState& Bullet, int32 TargetIndex)
		{
			return Bullet.HitTargets.Contains(TargetIndex);
		}
	}

	FBallisticsParams FBallisticsParams::FromSettings(const USweepSnipeSettings& Settings)
	{
		FBallisticsParams Params;
		Params.HitscanRange = Settings.HitscanRangeCm();
		Params.ProjectileSpeed = Settings.ProjectileSpeedCm();
		Params.MaxRange = Settings.MaxRangeCm();
		Params.RicochetMaxAngleDegrees = Settings.RicochetMaxAngleDegrees;
		Params.MaxRicochets = Settings.MaxRicochets;
		Params.RicochetSpeedKept = Settings.RicochetSpeedKept;
		Params.PenetrationDamageLoss = Settings.PenetrationDamageLoss;
		Params.MaxPenetrations = Settings.MaxPenetrations;
		return Params;
	}

	FBulletState FireHitscan(const FSweepSurface& InSurface, const FBallisticsParams& Params, IShotEnvironment& Env, FShotRecord& Record)
	{
		FSweepSurface Surface = InSurface;
		Surface.Range = FMath::Min(Params.HitscanRange, Params.MaxRange);

		FBulletState Bullet;
		Bullet.Position = Surface.Cur.Origin;
		Bullet.Direction = Surface.Cur.Direction;
		Bullet.Speed = Params.ProjectileSpeed;
		Bullet.bAlive = true;
		Record.Path.Add(Surface.Cur.Origin);

		// The bullet's real path is this tick's aim; world geometry on it stops (or bounces) the bullet.
		FWorldHit MainHit;
		const bool bMainBlocked = Surface.Range > 0.f && Env.TraceWorld(Surface.Cur.Origin, Surface.Cur.Origin + Surface.Cur.Direction * Surface.Range, MainHit);
		const float Limit = bMainBlocked ? MainHit.Distance : Surface.Range;

		// Anywhere on the swept surface, world geometry only hides what is behind it.
		auto IsOccluded = [&Env](const FVector& From, const FVector& To)
		{
			FWorldHit Ignored;
			return Env.TraceWorld(From, To, Ignored);
		};

		const TArray<FSectionHit> Hits = ResolveSweep(Surface, Env.GetCapsules(), Limit, IsOccluded);
		for (const FSectionHit& Hit : Hits)
		{
			if (ContainsTarget(Bullet, Hit.TargetIndex))
			{
				continue;
			}
			if (!HandleSectionHit(Hit, true, Params, Env, Bullet, Record))
			{
				Bullet.Position = Hit.Location;
				Bullet.DistanceTravelled = Hit.Distance;
				Bullet.bAlive = false;
				Record.Path.Add(Hit.Location);
				return Bullet;
			}
		}

		if (bMainBlocked)
		{
			Record.Path.Add(MainHit.Location);
			Bullet.DistanceTravelled = MainHit.Distance;
			HandleWorldHit(MainHit, true, Params, Bullet, Record);
		}
		else
		{
			Bullet.Position = Surface.Cur.Origin + Surface.Cur.Direction * Surface.Range;
			Bullet.DistanceTravelled = Surface.Range;
			Record.Path.Add(Bullet.Position);
		}

		if (Bullet.bAlive && Bullet.DistanceTravelled >= Params.MaxRange - UE_KINDA_SMALL_NUMBER)
		{
			Expire(Bullet, Record);
		}
		return Bullet;
	}

	void StepProjectile(FBulletState& Bullet, float DeltaSeconds, const FBallisticsParams& Params, IShotEnvironment& Env, FShotRecord& Record)
	{
		float Remaining = Bullet.Speed * DeltaSeconds;
		for (int32 Segment = 0; Bullet.bAlive && Remaining > UE_KINDA_SMALL_NUMBER && Segment < MaxSegmentsPerTick; ++Segment)
		{
			const float StepLength = FMath::Min(Remaining, Params.MaxRange - Bullet.DistanceTravelled);
			if (StepLength <= UE_KINDA_SMALL_NUMBER)
			{
				Expire(Bullet, Record);
				return;
			}

			const FVector Start = Bullet.Position;
			const FVector End = Start + Bullet.Direction * StepLength;
			FWorldHit WorldHit;
			const bool bBlocked = Env.TraceWorld(Start, End, WorldHit);
			const float Limit = bBlocked ? WorldHit.Distance : StepLength;

			for (const FSectionHit& Hit : ResolveRay(Start, Bullet.Direction, Limit, Env.GetCapsules()))
			{
				if (ContainsTarget(Bullet, Hit.TargetIndex))
				{
					continue;
				}
				if (!HandleSectionHit(Hit, false, Params, Env, Bullet, Record))
				{
					Bullet.Position = Hit.Location;
					Bullet.DistanceTravelled += Hit.Distance;
					Bullet.bAlive = false;
					Record.Path.Add(Hit.Location);
					return;
				}
			}

			if (bBlocked)
			{
				Record.Path.Add(WorldHit.Location);
				Bullet.DistanceTravelled += WorldHit.Distance;
				Remaining -= WorldHit.Distance;
				HandleWorldHit(WorldHit, false, Params, Bullet, Record);
				Remaining *= Params.RicochetSpeedKept;
			}
			else
			{
				Bullet.Position = End;
				Bullet.DistanceTravelled += StepLength;
				Remaining -= StepLength;
				Record.Path.Add(End);
			}
		}

		if (Bullet.bAlive && Bullet.DistanceTravelled >= Params.MaxRange - UE_KINDA_SMALL_NUMBER)
		{
			Expire(Bullet, Record);
		}
	}
}

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Combat/BallisticsMath.h"
#include "Combat/Vitals.h"

class USweepSnipeSettings;

/**
 * The life of one bullet, independent of UWorld: the instant hitscan segment that sweeps between two tick aims,
 * then a projectile stepped once per simulation tick. The world, the targets and damage come through IShotEnvironment,
 * so tests can drive it with simple geometry.
 */
namespace SweepSnipe::Ballistics
{
	struct FBallisticsParams
	{
		float HitscanRange = 0.f;
		float ProjectileSpeed = 0.f;
		float MaxRange = 0.f;
		float RicochetMaxAngleDegrees = 1.f;
		int32 MaxRicochets = 1;
		float RicochetSpeedKept = 0.6f;
		float PenetrationDamageLoss = 0.f;
		int32 MaxPenetrations = 0;

		SWEEPSNIPE_API static FBallisticsParams FromSettings(const USweepSnipeSettings& Settings);
	};

	struct FWorldHit
	{
		float Distance = 0.f;
		FVector Location = FVector::ZeroVector;
		FVector Normal = FVector::UpVector;
	};

	class IShotEnvironment
	{
	public:
		virtual ~IShotEnvironment() = default;

		/** First blocking world geometry on From -> To. */
		virtual bool TraceWorld(const FVector& From, const FVector& To, FWorldHit& OutHit) = 0;

		/** Damage sections of every target, at the moment currently being simulated. */
		virtual TConstArrayView<FSectionCapsule> GetCapsules() = 0;

		/** Apply a hit at Location, by a bullet flying along Direction, to a target and report its shield at impact. A prediction-only environment applies nothing. */
		virtual FHitOutcome ApplyHit(int32 TargetIndex, EDamageSection Section, float DamageScale, const FVector& Location, const FVector& Direction) = 0;
	};

	enum class EShotEventType : uint8
	{
		SectionHit,
		WorldImpact,
		Ricochet,
		Expired,
	};

	struct FShotEvent
	{
		EShotEventType Type = EShotEventType::WorldImpact;
		FVector Location = FVector::ZeroVector;
		FVector Normal = FVector::UpVector;
		int32 TargetIndex = INDEX_NONE;
		int32 CapsuleIndex = INDEX_NONE;
		EDamageSection Section = EDamageSection::None;
		bool bKilled = false;
		bool bPassedThrough = false;
		/** True when it happened in the instant hitscan segment rather than in projectile flight. */
		bool bHitscan = false;
	};

	/** What a bullet did, for tracers, hit feedback and the debug view. */
	struct FShotRecord
	{
		/** The bullet's path as a polyline, starting at the shooter. */
		TArray<FVector> Path;
		TArray<FShotEvent> Events;
	};

	struct FBulletState
	{
		FVector Position = FVector::ZeroVector;
		FVector Direction = FVector::ForwardVector;
		float Speed = 0.f;
		float DistanceTravelled = 0.f;
		int32 Ricochets = 0;
		int32 Penetrations = 0;
		float DamageScale = 1.f;
		/** Each target is hit at most once per bullet. */
		TArray<int32, TInlineAllocator<4>> HitTargets;
		bool bAlive = false;
	};

	/**
	 * Resolve the firing tick: the hitscan segment along this tick's aim, sweeping the surface back to last tick's aim.
	 * Returns the bullet ready to continue as a projectile from the next tick (or dead).
	 */
	SWEEPSNIPE_API FBulletState FireHitscan(const FSweepSurface& Surface, const FBallisticsParams& Params, IShotEnvironment& Env, FShotRecord& Record);

	/** Advance a projectile by one simulation tick with continuous collision. Bounced bullets never sweep. */
	SWEEPSNIPE_API void StepProjectile(FBulletState& Bullet, float DeltaSeconds, const FBallisticsParams& Params, IShotEnvironment& Env, FShotRecord& Record);
}

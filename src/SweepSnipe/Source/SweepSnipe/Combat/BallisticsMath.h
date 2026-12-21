// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Settings/SweepSnipeSettings.h"

/**
 * Pure geometry for shots: no UWorld, no actors. Everything here is covered by automation tests.
 * Distances are centimetres.
 */
namespace SweepSnipe::Ballistics
{
	/** A damage section in world space for one moment. */
	struct FSectionCapsule
	{
		FVector A = FVector::ZeroVector;
		FVector B = FVector::ZeroVector;
		float Radius = 0.f;
		EDamageSection Type = EDamageSection::None;
		/** Which target (player or dummy) this section belongs to. */
		int32 TargetIndex = INDEX_NONE;
		/** Index of the section within its target's definitions. */
		int32 SectionIndex = INDEX_NONE;
	};

	/** The shooter's view for one simulation tick. Direction is normalized. */
	struct FAimSample
	{
		FVector Origin = FVector::ZeroVector;
		FVector Direction = FVector::ForwardVector;
	};

	/**
	 * The surface a shot's hitscan segment covers: every ray between last tick's aim and this tick's aim, out to Range.
	 * The rays move in a straight line in aim space (a great circle) and the origin moves linearly.
	 */
	struct FSweepSurface
	{
		FAimSample Prev;
		FAimSample Cur;
		float Range = 0.f;

		SWEEPSNIPE_API FVector OriginAt(float Alpha) const;
		SWEEPSNIPE_API FVector DirectionAt(float Alpha) const;
		/** Angle between the two aims, in degrees. */
		SWEEPSNIPE_API float SweepAngleDegrees() const;
	};

	/** A damage section reached by a shot. */
	struct FSectionHit
	{
		int32 CapsuleIndex = INDEX_NONE;
		int32 TargetIndex = INDEX_NONE;
		EDamageSection Type = EDamageSection::None;
		/** Distance along the ray that reached it, from that ray's origin. */
		float Distance = 0.f;
		/** Where across the sweep the reaching ray lies: 0 = last tick's aim, 1 = this tick's aim. */
		float SweepAlpha = 1.f;
		FVector Location = FVector::ZeroVector;
		FVector Normal = FVector::UpVector;
	};

	/** Returns true when world geometry blocks the straight line From -> To. */
	using FOcclusionFn = TFunctionRef<bool(const FVector& From, const FVector& To)>;

	/** Squared distance between segments P0-P1 and Q0-Q1; OutS / OutT are the closest points' parameters. */
	SWEEPSNIPE_API float SegmentSegmentDistanceSquared(const FVector& P0, const FVector& P1, const FVector& Q0, const FVector& Q1, float& OutS, float& OutT);

	/**
	 * First intersection of a ray with a capsule, within MaxDistance. Direction must be normalized.
	 * A ray starting inside the capsule hits at distance 0.
	 */
	SWEEPSNIPE_API bool RayCapsule(const FVector& Origin, const FVector& Direction, float MaxDistance, const FVector& A, const FVector& B, float Radius, float& OutDistance, FVector& OutNormal);

	/**
	 * Where a sweep surface first reaches a capsule, ignoring parts of the surface that world geometry hides.
	 * "First" is the smallest distance from the shooter along any ray of the surface.
	 */
	SWEEPSNIPE_API TOptional<FSectionHit> SweepCapsule(const FSweepSurface& Surface, const FSectionCapsule& Capsule, FOcclusionFn IsOccluded);

	/**
	 * Every target a sweep surface reaches before MaxDistance, nearest section per target, sorted by distance.
	 * Geometric: no section takes priority over another.
	 */
	SWEEPSNIPE_API TArray<FSectionHit> ResolveSweep(const FSweepSurface& Surface, TConstArrayView<FSectionCapsule> Capsules, float MaxDistance, FOcclusionFn IsOccluded);

	/** Every target a straight segment reaches, nearest section per target, sorted by distance. */
	SWEEPSNIPE_API TArray<FSectionHit> ResolveRay(const FVector& Origin, const FVector& Direction, float Length, TConstArrayView<FSectionCapsule> Capsules);

	/** Angle in degrees between a travel direction and the surface it meets (0 = grazing, 90 = head on). */
	SWEEPSNIPE_API float ImpactAngleDegrees(const FVector& Direction, const FVector& SurfaceNormal);

	/** True when a bullet meeting a surface at this angle, having already bounced BouncesSoFar times, bounces again. */
	SWEEPSNIPE_API bool ShouldRicochet(const FVector& Direction, const FVector& SurfaceNormal, float MaxAngleDegrees, int32 BouncesSoFar, int32 MaxBounces);

	/** Mirror a direction about a surface. */
	SWEEPSNIPE_API FVector Reflect(const FVector& Direction, const FVector& SurfaceNormal);

	/** True when a bullet passes through a player it hit: they had no shield at impact and the limit allows it. */
	SWEEPSNIPE_API bool PassesThrough(float ShieldAtImpact, int32 PenetrationsSoFar, int32 MaxPenetrations);

	/** Rotate a direction by up to MaxAngleDegrees in a random direction (uniform over the cone's cross-section). */
	SWEEPSNIPE_API FVector ApplySpread(const FVector& Direction, float MaxAngleDegrees, FRandomStream& Stream);

	/** The rotation that turns Aim into its spread direction; apply it to both tick aims so the sweep keeps its shape. */
	SWEEPSNIPE_API FQuat SpreadRotation(const FVector& Aim, float MaxAngleDegrees, FRandomStream& Stream);
}

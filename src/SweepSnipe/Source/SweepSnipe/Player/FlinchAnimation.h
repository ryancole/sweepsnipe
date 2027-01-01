// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * A living player jolted by a hit, keyframed in code: the chest is knocked the way the hit went and turned by one off to a
 * side, the gun jumps in the hands, and both swing back a little too far and settle. Only for show: the head, which others
 * aim at, stays put, and the damage sections don't follow (UBodyMeshComponent::GetHitTransform).
 */
namespace SweepSnipe::FlinchAnimation
{
	/** Until the body is still again. */
	constexpr float FlinchSeconds = 0.4f;

	/** However many hits come together (cm, degrees). */
	constexpr float FurthestPush = 5.f;
	constexpr float FurthestTwist = 16.f;

	struct FPose
	{
		/** How far the chest moves (cm). Mesh space, as the hit: +X left, +Y forward. */
		FVector Push = FVector::ZeroVector;

		/** How far the chest turns (degrees): the left shoulder forward. */
		float TorsoTwist = 0.f;

		/** The gun in the hands, about the grip: X forward, Y right, Z up. */
		FRotator RifleTurn = FRotator::ZeroRotator;

		bool IsRest() const { return Push.IsNearlyZero() && FMath::IsNearlyZero(TorsoTwist) && RifleTurn.IsNearlyZero(); }
	};

	/** In mesh space: which way the hit went, and where it landed from the middle of the chest (cm). */
	struct FHit
	{
		FVector Direction = FVector::ZeroVector;
		FVector Offset = FVector::ZeroVector;
		double Time = 0.0;
	};

	/** This long after a hit. At rest before and after. */
	SWEEPSNIPE_API FPose Evaluate(const FHit& Hit, float Seconds);

	/** Everything still felt at Time. */
	SWEEPSNIPE_API FPose Evaluate(TConstArrayView<FHit> Hits, double Time);
}

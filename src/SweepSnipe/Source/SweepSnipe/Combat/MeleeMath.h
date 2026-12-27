// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Combat/BallisticsMath.h"

/** Who a melee attack reaches, independent of UWorld so it can be tested alone. Distances are centimetres. */
namespace SweepSnipe::Melee
{
	struct FReached
	{
		int32 TargetIndex = INDEX_NONE;
		/** From the eye to the surface of the section reached. */
		float Distance = 0.f;
		FVector Location = FVector::ZeroVector;
	};

	/**
	 * The nearest target with a damage section within Reach of the eye and HalfAngleDegrees of the aim, and nothing in the
	 * way. Which section doesn't matter to a melee, only whose it is.
	 */
	SWEEPSNIPE_API TOptional<FReached> FindTarget(const Ballistics::FAimSample& View, float Reach, float HalfAngleDegrees,
		TConstArrayView<Ballistics::FSectionCapsule> Capsules, Ballistics::FOcclusionFn IsOccluded);

	/** Whether a point is within Reach of the eye and HalfAngleDegrees of the aim: for things, not people. */
	SWEEPSNIPE_API bool IsInReach(const Ballistics::FAimSample& View, const FVector& Point, float Reach, float HalfAngleDegrees);

	/** Whether an attack going along Direction lands on the back of someone facing along Facing. Heights don't matter. */
	SWEEPSNIPE_API bool IsFromBehind(const FVector& Direction, const FVector& Facing, float HalfAngleDegrees);
}

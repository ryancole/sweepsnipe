// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * The reload, keyframed in code for first person and reused on the body others see: the bolt is lifted and pulled back, the left hand swaps the magazine, the
 * bolt is pushed home and the rifle settles. Everything is in the rifle's space (cm: X toward the muzzle, Y right, Z up,
 * origin at the grip) except the rifle itself, which moves relative to where the view normally holds it.
 */
namespace SweepSnipe::ReloadAnimation
{
	/** The length the keys are timed for. Play passes a fraction, so another reload time stretches them. */
	constexpr float KeyedSeconds = 1.3f;

	/** A hand leaving its place on the rifle to hold something else. */
	struct FHand
	{
		/** 0 = where the stance has it, 1 = at Grip. */
		float Weight = 0.f;

		/** The hand bone. */
		FTransform Grip = FTransform::Identity;

		/** Which way the forearm runs from the hand to the elbow, at Grip. */
		FVector ForearmDirection = FVector(-1.f, 0.f, 0.f);

		/** 0 = the fingers are closed as in the stance, 1 = open. */
		float Open = 0.f;
	};

	struct FPose
	{
		/** Added to the rifle's place in the view (camera axes). It turns about the grip. */
		FVector RifleOffset = FVector::ZeroVector;
		FRotator RifleTurn = FRotator::ZeroRotator;

		/** The moving pieces, relative to where they rest. */
		FTransform Bolt = FTransform::Identity;
		FTransform Magazine = FTransform::Identity;

		FHand LeftHand;
		FHand RightHand;
	};

	/** The pose a fraction (0..1) of the way through the reload. Both ends are the rest pose. */
	SWEEPSNIPE_API FPose Evaluate(float Fraction);

	/** How long the bolt takes to cycle by itself after a shot. Its sounds (S_RifleCycle1 and on) click as it opens and as it shuts. */
	constexpr float BoltCycleSeconds = 0.16f;

	/** With the rifle settling again after it. */
	constexpr float ShotCycleSeconds = 0.34f;

	/**
	 * The pose this long after the bolt begins to cycle. The hands stay where they are. The rifle rocks with the bolt and
	 * leans to show it, as it's otherwise hidden behind the scope in first person.
	 */
	SWEEPSNIPE_API FPose EvaluateShotCycle(float Seconds);
}

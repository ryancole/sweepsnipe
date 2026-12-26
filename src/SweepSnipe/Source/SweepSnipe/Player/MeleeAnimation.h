// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * The melee attack, keyframed in code: both hands stay on the rifle, draw it back and swing the stock round into whatever
 * is in front. The attacker's view and the body others see have keys of their own, and share the timing.
 */
namespace SweepSnipe::MeleeAnimation
{
	/** The times the keys are made for. Others stretch them, before and after the blow separately. */
	constexpr float KeyedHitSeconds = 0.2f;
	constexpr float KeyedSeconds = 0.9f;

	struct FPose
	{
		/** Added to the rifle's place: in the view for the attacker, along the rifle for the body. It turns about the grip. */
		FVector RifleOffset = FVector::ZeroVector;
		FRotator RifleTurn = FRotator::ZeroRotator;

		/** Degrees the chest turns, on the body only: positive brings the left shoulder forward. */
		float TorsoTwist = 0.f;
	};

	/** The attacker's view this long into an attack that lands at HitSeconds and ends at AttackSeconds. Both ends are the rest pose. */
	SWEEPSNIPE_API FPose Evaluate(float Seconds, float HitSeconds, float AttackSeconds);

	/** The same on the body others see. */
	SWEEPSNIPE_API FPose EvaluateBody(float Seconds, float HitSeconds, float AttackSeconds);
}

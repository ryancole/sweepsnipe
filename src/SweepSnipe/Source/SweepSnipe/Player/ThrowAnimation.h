// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Player/ReloadAnimation.h"

/**
 * The grenade throw, keyframed in code: the left hand drops off the rifle, comes up with a grenade, throws it and goes
 * back, while the right hand keeps the rifle down out of the way. The thrower's view and the body others see have keys of
 * their own for the hand, and share the timing. The hand and the grenade go where the player looks (cm: X forward, Y
 * right, Z up along the aim).
 */
namespace SweepSnipe::ThrowAnimation
{
	/** The times the keys are made for. Others stretch them, before and after the release separately. */
	constexpr float KeyedReleaseSeconds = 0.25f;
	constexpr float KeyedSeconds = 0.8f;

	struct FPose
	{
		/** Added to the rifle's place in the view. It turns about the grip. */
		FVector RifleOffset = FVector::ZeroVector;
		FRotator RifleTurn = FRotator::ZeroRotator;

		/** Along the aim, unlike a reload's, which is in the rifle's space. */
		ReloadAnimation::FHand LeftHand;

		/** Degrees the chest turns into the throw, on the body only: positive brings the left shoulder forward. */
		float TorsoTwist = 0.f;

		/** The grenade, while it's in the hand. */
		bool bHoldingGrenade = false;
		FTransform Grenade = FTransform::Identity;
	};

	/**
	 * The thrower's view this long into a throw that lets go at ReleaseSeconds and ends at ThrowSeconds. The origin is the
	 * eye. Both ends are the rest pose.
	 */
	SWEEPSNIPE_API FPose Evaluate(float Seconds, float ReleaseSeconds, float ThrowSeconds);

	/** The same on the body others see. The origin is midway between the shoulders. */
	SWEEPSNIPE_API FPose EvaluateBody(float Seconds, float ReleaseSeconds, float ThrowSeconds);
}

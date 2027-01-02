// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * The rifle's kick as it fires, keyframed in code: driven hard back into the shoulder with the muzzle rising, held there a
 * moment by its weight, then pushed forward again, a little too far, and settled. The hands stay on it and the arms take
 * the blow. Only for show: the view's own recoil is RecoilDegrees in the settings. It adds to whatever else moves the
 * rifle, such as the bolt cycling as it settles.
 */
namespace SweepSnipe::RecoilAnimation
{
	/** Until the rifle is still again. */
	constexpr float RecoilSeconds = 0.46f;

	struct FPose
	{
		/** Added to the rifle's place (camera axes in first person, along the aim on the body: X forward, Y right, Z up). It turns about the grip. On the body the right shoulder goes along. */
		FVector RifleOffset = FVector::ZeroVector;
		FRotator RifleTurn = FRotator::ZeroRotator;

		/** First person: how far the elbows have yet to follow the hands, which bends the arms (cm, rifle space). */
		FVector ElbowLag = FVector::ZeroVector;

		/** On the body: how far the chest turns, the right shoulder going back with the stock (degrees). */
		float TorsoTwist = 0.f;
	};

	/** First person, this long after the shot. At rest before and after. */
	SWEEPSNIPE_API FPose Evaluate(float Seconds);

	/** The body others see. */
	SWEEPSNIPE_API FPose EvaluateBody(float Seconds);
}

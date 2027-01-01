// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Leaving the ground and landing: the body eases from how it looked into how it falls, stands or runs. Landing, the feet are
 * down first, and the knees give with the impact. Worked out from leaving and reaching the ground alone, so every machine
 * does it for itself.
 */
namespace SweepSnipe::AirTransition
{
	struct FPose
	{
		/** In the air. When this changes, how the body looks is what it eases out of. */
		bool bFalling = false;

		/** How much is left of how it looked (0..1), and of the height that had the feet at. */
		float Before = 0.f;
		float FootHeight = 0.f;

		/** How far the hips sink (cm). */
		float Dip = 0.f;
	};

	class SWEEPSNIPE_API FTransition
	{
	public:
		/** VerticalSpeed is upward (cm/s). Crouched bodies change at once: crouching in the air has its own way of moving the legs. */
		void Update(float DeltaTime, bool bFalling, bool bCrouched, float VerticalSpeed);

		const FPose& GetPose() const { return Pose; }

	private:
		FPose Pose;
		float FallSpeed = 0.f;
		float Impact = 0.f;
		/** Since leaving the ground or landing. Negative when there's nothing to show. */
		float Seconds = -1.f;
	};
}

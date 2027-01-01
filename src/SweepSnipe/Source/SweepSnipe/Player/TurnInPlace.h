// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Turning on the spot: the feet stay planted while the chest turns with the aim, until it's too far round. Then they step
 * after it one at a time, the foot on the side of the turn first. Worked out from the body's heading alone, so every
 * machine does it for itself and nothing is replicated.
 */
namespace SweepSnipe::TurnInPlace
{
	/** The feet follow once the chest is this far round from one of them, or sooner in a fast turn (degrees). */
	constexpr float StartDegrees = 40.f;

	/** A foot is never further behind than this, or the hips would break: a faster turn drags it along (degrees). */
	constexpr float FurthestDegrees = 75.f;

	struct FFoot
	{
		/** The heading it's still planted for, in the world (degrees): it stands where the animation has it for a body facing that way. */
		float Yaw = 0.f;

		/** How high it's picked up (cm). */
		float Lift = 0.f;
	};

	class SWEEPSNIPE_API FTurn
	{
	public:
		/** Heading is where the body faces (degrees). Moving and falling have their own steps: the feet then go back to the animation. */
		void Update(float DeltaTime, float Heading, bool bStanding);

		/** Left, then right. */
		const FFoot& GetFoot(int32 Index) const { return Feet[Index]; }

		bool IsStepping() const { return Stepping != INDEX_NONE; }

	private:
		void StartStep(int32 Foot);
		void ChooseStep();

		FFoot Feet[2];

		/** How far each foot is round from the heading (degrees): negative after a turn to the right. */
		float Offsets[2] = { 0.f, 0.f };

		float LastHeading = 0.f;
		bool bStarted = false;

		/** Smoothed (degrees per second). */
		float TurnRate = 0.f;

		/** How long the body has hardly turned. */
		float SettledSeconds = 0.f;

		/** The foot in the air, if any. */
		int32 Stepping = INDEX_NONE;
		float StepFrom = 0.f;
		float StepAlpha = 0.f;
		float StepLift = 0.f;
	};
}

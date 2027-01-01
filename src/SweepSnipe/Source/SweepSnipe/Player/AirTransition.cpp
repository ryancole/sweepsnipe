// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/AirTransition.h"

namespace
{
	constexpr float TakeoffSeconds = 0.25f;
	constexpr float LandingSeconds = 0.22f;

	/** Landing, the feet are on the ground well before the legs have settled. */
	constexpr float FeetDownSeconds = 0.06f;

	/** The knees have given the most after the first, and are back by the second. */
	constexpr float DeepestSeconds = 0.08f;
	constexpr float SettledSeconds = 0.4f;

	/** How far the hips sink after a jump on level ground, and at most, as the chest stays where it is (cm). */
	constexpr float JumpDip = 6.f;
	constexpr float DeepestDip = 8.f;
	constexpr float JumpSpeed = 420.f;
}

namespace SweepSnipe::AirTransition
{
	void FTransition::Update(float DeltaTime, bool bFalling, bool bCrouched, float VerticalSpeed)
	{
		if (bFalling != Pose.bFalling)
		{
			Seconds = bCrouched ? -1.f : 0.f;
			Impact = bFalling ? 0.f : FMath::Min(JumpDip * FallSpeed / JumpSpeed, DeepestDip);
		}
		FallSpeed = bFalling ? FMath::Max(-VerticalSpeed, 0.f) : 0.f;
		Pose = FPose();
		Pose.bFalling = bFalling;
		if (Seconds < 0.f)
		{
			return;
		}
		Seconds += DeltaTime;
		if (Seconds >= SettledSeconds)
		{
			Seconds = -1.f;
			return;
		}
		Pose.Before = 1.f - FMath::SmoothStep(0.f, bFalling ? TakeoffSeconds : LandingSeconds, Seconds);
		if (bFalling)
		{
			Pose.FootHeight = 1.f;
			return;
		}
		Pose.FootHeight = 1.f - FMath::SmoothStep(0.f, FeetDownSeconds, Seconds);
		const float Along = Seconds / DeepestSeconds;
		Pose.Dip = Impact * Along * FMath::Exp(1.f - Along) * (1.f - FMath::SmoothStep(0.5f * SettledSeconds, SettledSeconds, Seconds));
	}
}

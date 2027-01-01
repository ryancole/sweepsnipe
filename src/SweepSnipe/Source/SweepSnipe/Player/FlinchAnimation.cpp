// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/FlinchAnimation.h"
#include "Player/AnimationKeys.h"

namespace SweepSnipe::FlinchAnimation
{
	using namespace AnimationKeys;

	namespace
	{
		/** How much of the jolt: all at once, held a moment, past the middle and still. */
		const TKey<float> Jolt[] = { { 0.f, 0.f }, { 0.05f, 1.f, EEase::Out }, { 0.09f, 0.9f }, { 0.25f, -0.15f }, { FlinchSeconds, 0.f } };

		/** From one hit, at its most (cm, degrees). */
		constexpr float Push = 4.f;
		constexpr float Twist = 12.f;
		/** A hit this far to the side of the spine turns the chest all the way (cm). */
		constexpr double FullTwistOffset = 15.0;
		/** From the front the muzzle jumps up, from behind it dips. */
		constexpr float MuzzleJump = 5.f;
		/** The gun goes round with the chest, by this much of its turn. */
		constexpr float GunFollowsTwist = 0.4f;
		/** From a side, the muzzle swings away from it. */
		constexpr float MuzzleSwing = 6.f;
		constexpr float FurthestYaw = 9.f;
	}

	FPose Evaluate(const FHit& Hit, float Seconds)
	{
		FPose Pose;
		if (Seconds > 0.f && Seconds < FlinchSeconds)
		{
			const float Amount = Sample(Jolt, Seconds);
			const FVector Way(Hit.Direction.X, Hit.Direction.Y, 0.0);
			Pose.Push = Way * Push * Amount;
			Pose.TorsoTwist = Amount * Twist * float(FMath::Clamp((Hit.Offset.X * Way.Y - Hit.Offset.Y * Way.X) / FullTwistOffset, -1.0, 1.0));
			Pose.RifleTurn = FRotator(-Way.Y * MuzzleJump * Amount, Pose.TorsoTwist * GunFollowsTwist - Way.X * MuzzleSwing * Amount, 0.0);
		}
		return Pose;
	}

	FPose Evaluate(TConstArrayView<FHit> Hits, double Time)
	{
		FPose Sum;
		for (const FHit& Hit : Hits)
		{
			const FPose Pose = Evaluate(Hit, float(Time - Hit.Time));
			Sum.Push += Pose.Push;
			Sum.TorsoTwist += Pose.TorsoTwist;
			Sum.RifleTurn += Pose.RifleTurn;
		}
		Sum.Push = Sum.Push.GetClampedToMaxSize(FurthestPush);
		Sum.TorsoTwist = FMath::Clamp(Sum.TorsoTwist, -FurthestTwist, FurthestTwist);
		Sum.RifleTurn.Pitch = FMath::Clamp(Sum.RifleTurn.Pitch, -MuzzleJump * 1.5, MuzzleJump * 1.5);
		Sum.RifleTurn.Yaw = FMath::Clamp(Sum.RifleTurn.Yaw, -FurthestYaw, FurthestYaw);
		return Sum;
	}
}

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/MeleeAnimation.h"
#include "Player/AnimationKeys.h"

namespace SweepSnipe::MeleeAnimation
{
	using namespace AnimationKeys;

	namespace
	{
		// ---- Keys, in seconds. Drawn back by 0.09, lands at 0.2, follows through and comes back to the shoulder. ----

		const TKey<FVector> RifleOffset[] = {
			{ 0.f, FVector::ZeroVector },
			{ 0.09f, FVector(-10.f, 8.f, -2.f) },
			{ KeyedHitSeconds, FVector(14.f, -16.f, 8.f) },
			{ 0.3f, FVector(10.f, -24.f, 4.f) },
			{ 0.55f, FVector(-3.f, -5.f, -8.f) },
			{ KeyedSeconds, FVector::ZeroVector },
		};
		const TKey<FVector> RifleTurn[] = { // Roll, pitch, yaw.
			{ 0.f, FVector::ZeroVector },
			{ 0.09f, FVector(-10.f, 14.f, 16.f) },
			{ KeyedHitSeconds, FVector(-30.f, 12.f, -95.f) },
			{ 0.3f, FVector(-36.f, 4.f, -112.f) },
			{ 0.55f, FVector(-12.f, -8.f, -28.f) },
			{ KeyedSeconds, FVector::ZeroVector },
		};

		// ---- On the body the arms have to reach, so the chest does much of the turning. ----

		const TKey<FVector> BodyOffset[] = {
			{ 0.f, FVector::ZeroVector },
			{ 0.09f, FVector(-6.f, 4.f, 0.f) },
			{ KeyedHitSeconds, FVector(20.f, -2.f, 2.f) },
			{ 0.3f, FVector(18.f, -8.f, -2.f) },
			{ 0.55f, FVector(4.f, 0.f, -6.f) },
			{ KeyedSeconds, FVector::ZeroVector },
		};
		const TKey<FVector> BodyTurn[] = {
			{ 0.f, FVector::ZeroVector },
			{ 0.09f, FVector(-5.f, 10.f, 10.f) },
			{ KeyedHitSeconds, FVector(-20.f, 10.f, -70.f) },
			{ 0.3f, FVector(-25.f, 0.f, -85.f) },
			{ 0.55f, FVector(-8.f, -5.f, -22.f) },
			{ KeyedSeconds, FVector::ZeroVector },
		};
		const TKey<float> BodyTwist[] = { { 0.f, 0.f }, { 0.09f, 14.f }, { KeyedHitSeconds + 0.02f, -34.f }, { 0.35f, -30.f }, { 0.8f, 0.f } };

		/** Into the keys' time; false outside the attack. */
		bool ToKeyed(float Seconds, float HitSeconds, float AttackSeconds, float& OutTime)
		{
			if (Seconds <= 0.f || Seconds >= AttackSeconds)
			{
				return false;
			}
			OutTime = Seconds >= HitSeconds
				? FMath::GetMappedRangeValueClamped(FVector2f(HitSeconds, AttackSeconds), FVector2f(KeyedHitSeconds, KeyedSeconds), Seconds)
				: Seconds / HitSeconds * KeyedHitSeconds;
			return true;
		}
	}

	FPose Evaluate(float Seconds, float HitSeconds, float AttackSeconds)
	{
		FPose Pose;
		float Time = 0.f;
		if (ToKeyed(Seconds, HitSeconds, AttackSeconds, Time))
		{
			Pose.RifleOffset = SampleFlowing(RifleOffset, Time);
			Pose.RifleTurn = ToRotator(SampleFlowing(RifleTurn, Time));
		}
		return Pose;
	}

	FPose EvaluateBody(float Seconds, float HitSeconds, float AttackSeconds)
	{
		FPose Pose;
		float Time = 0.f;
		if (ToKeyed(Seconds, HitSeconds, AttackSeconds, Time))
		{
			Pose.RifleOffset = SampleFlowing(BodyOffset, Time);
			Pose.RifleTurn = ToRotator(SampleFlowing(BodyTurn, Time));
			Pose.TorsoTwist = Sample(BodyTwist, Time);
		}
		return Pose;
	}
}

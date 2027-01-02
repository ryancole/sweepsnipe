// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/RecoilAnimation.h"
#include "Player/AnimationKeys.h"

namespace SweepSnipe::RecoilAnimation
{
	using namespace AnimationKeys;

	namespace
	{
		// ---- Keys, in seconds. All the way back by 0.04, on its way home from 0.08, past it at 0.27, then still. ----

		const TKey<FVector> RifleOffset[] = {
			{ 0.f, FVector::ZeroVector },
			{ 0.04f, FVector(-8.f, 0.3f, 1.6f) },
			{ 0.08f, FVector(-7.4f, 0.4f, 2.f) },
			{ 0.18f, FVector(-2.4f, 0.1f, 0.4f) },
			{ 0.27f, FVector(0.8f, 0.f, -0.5f) },
			{ 0.36f, FVector(-0.2f, 0.f, 0.15f) },
			{ RecoilSeconds, FVector::ZeroVector },
		};

		/** The muzzle is over a metre ahead of the grip, so each degree of pitch lifts it 2 cm. It gets to its highest after the gun is furthest back. */
		const TKey<FVector> RifleTurn[] = { // Roll, pitch, yaw.
			{ 0.f, FVector::ZeroVector },
			{ 0.05f, FVector(0.8f, 2.6f, 0.3f) },
			{ 0.09f, FVector(0.7f, 3.1f, 0.4f) },
			{ 0.19f, FVector(0.2f, 0.8f, 0.1f) },
			{ 0.28f, FVector(-0.2f, -0.45f, 0.f) },
			{ 0.37f, FVector(0.f, 0.12f, 0.f) },
			{ RecoilSeconds, FVector::ZeroVector },
		};

		/** The hands go back with the gun at once and the elbows after them, dipping. */
		const TKey<FVector> ElbowLag[] = {
			{ 0.f, FVector::ZeroVector },
			{ 0.04f, FVector(6.f, 0.f, -1.5f) },
			{ 0.1f, FVector(3.5f, 0.f, -3.f) },
			{ 0.2f, FVector(-1.f, 0.f, -1.5f) },
			{ 0.32f, FVector::ZeroVector },
		};

		// ---- On the body the stock is against the shoulder, which gives as far as the gun comes back, and the chest turns with it.
		// Further than a real one, to be seen across a map. ----

		const TKey<FVector> BodyOffset[] = {
			{ 0.f, FVector::ZeroVector },
			{ 0.05f, FVector(-4.5f, 0.f, 0.5f) },
			{ 0.11f, FVector(-4.f, 0.f, 0.6f) },
			{ 0.22f, FVector(-1.3f, 0.f, 0.1f) },
			{ 0.32f, FVector(0.3f, 0.f, 0.f) },
			{ RecoilSeconds, FVector::ZeroVector },
		};
		const TKey<float> BodyTwist[] = { { 0.f, 0.f }, { 0.05f, 9.f, EEase::Out }, { 0.09f, 8.5f }, { 0.28f, -1.f }, { RecoilSeconds, 0.f } };
	}

	FPose Evaluate(float Seconds)
	{
		FPose Pose;
		if (Seconds > 0.f && Seconds < RecoilSeconds)
		{
			Pose.RifleOffset = SampleFlowing(RifleOffset, Seconds);
			Pose.RifleTurn = ToRotator(SampleFlowing(RifleTurn, Seconds));
			Pose.ElbowLag = SampleFlowing(ElbowLag, Seconds);
		}
		return Pose;
	}

	FPose EvaluateBody(float Seconds)
	{
		FPose Pose;
		if (Seconds > 0.f && Seconds < RecoilSeconds)
		{
			Pose.RifleOffset = SampleFlowing(BodyOffset, Seconds);
			Pose.RifleTurn = ToRotator(SampleFlowing(RifleTurn, Seconds));
			Pose.TorsoTwist = Sample(BodyTwist, Seconds);
		}
		return Pose;
	}
}

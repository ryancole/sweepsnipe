// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/ThrowAnimation.h"
#include "Player/AnimationKeys.h"

namespace SweepSnipe::ThrowAnimation
{
	using namespace AnimationKeys;

	namespace
	{
		// ---- Keys, in seconds. The hand has a grenade by 0.08, is wound up at 0.15 and lets go at 0.25. ----

		const TKey<float> HandWeight[] = { { 0.f, 0.f }, { 0.08f, 1.f }, { 0.48f, 1.f }, { 0.72f, 0.f } };

		/** Flung open as it lets go, then relaxing to close on the rifle. */
		const TKey<float> HandOpen[] = { { 0.23f, 0.f }, { 0.28f, 1.f, EEase::Out }, { 0.4f, 0.7f }, { 0.68f, 0.f } };

		/** When the hand is out of view, and so can come back with a grenade. */
		constexpr float GrabSeconds = 0.08f;

		/** What the hand holds, or held. It lets go about where the real grenade appears on screen. */
		const TKey<FVector> HeldPosition[] = {
			{ 0.08f, FVector(38.f, -20.f, -27.f) },
			{ 0.15f, FVector(38.f, -20.f, -5.f) },
			{ KeyedReleaseSeconds, FVector(56.f, -14.f, -9.f) },
			{ 0.33f, FVector(62.f, -6.f, -17.f) },
			{ 0.48f, FVector(52.f, -8.f, -34.f) },
		};

		/** Which way the fingers point and the palm faces. */
		const TKey<FVector> Fingers[] = {
			{ 0.08f, FVector(0.7f, 0.2f, 0.7f) },
			{ 0.15f, FVector(0.3f, 0.1f, 0.95f) },
			{ KeyedReleaseSeconds, FVector(0.8f, 0.15f, 0.55f) },
			{ 0.33f, FVector(0.9f, 0.35f, -0.25f) },
			{ 0.48f, FVector(0.9f, 0.3f, 0.1f) },
		};
		const TKey<FVector> Palm[] = {
			{ 0.08f, FVector(0.f, 0.9f, 0.4f) },
			{ 0.15f, FVector(0.35f, 0.9f, 0.f) },
			{ KeyedReleaseSeconds, FVector(0.5f, 0.6f, -0.6f) },
			{ 0.33f, FVector(-0.2f, 0.4f, -0.9f) },
			{ 0.48f, FVector(-0.1f, 0.9f, 0.3f) },
		};

		// ---- The same on the body: from the belt to beside the head, over the shoulder and down across the chest. ----

		const TKey<FVector> BodyHeldPosition[] = {
			{ 0.08f, FVector(14.f, -30.f, -26.f) },
			{ 0.15f, FVector(-6.f, -36.f, 16.f) },
			{ KeyedReleaseSeconds, FVector(42.f, -16.f, 14.f) },
			{ 0.33f, FVector(48.f, 0.f, -12.f) },
			{ 0.48f, FVector(38.f, -4.f, -26.f) },
		};
		const TKey<FVector> BodyFingers[] = {
			{ 0.08f, FVector(0.8f, 0.1f, -0.3f) },
			{ 0.15f, FVector(-0.2f, 0.1f, 0.95f) },
			{ KeyedReleaseSeconds, FVector(0.6f, 0.1f, 0.8f) },
			{ 0.33f, FVector(0.8f, 0.4f, -0.5f) },
			{ 0.48f, FVector(0.9f, 0.3f, 0.f) },
		};
		const TKey<FVector> BodyPalm[] = {
			{ 0.08f, FVector(0.f, 0.9f, 0.4f) },
			{ 0.15f, FVector(0.9f, 0.4f, 0.1f) },
			{ KeyedReleaseSeconds, FVector(0.8f, 0.2f, -0.6f) },
			{ 0.33f, FVector(-0.4f, 0.2f, -0.9f) },
			{ 0.48f, FVector(-0.1f, 0.9f, 0.2f) },
		};

		/** Wound back, then swung through with the arm. */
		const TKey<float> BodyTwist[] = { { 0.f, 0.f }, { 0.14f, -28.f }, { 0.31f, 26.f }, { 0.42f, 20.f }, { 0.75f, 0.f } };

		/** Lowered in the right hand, and rocked by the throw. */
		const TKey<FVector> RifleOffset[] = {
			{ 0.f, FVector::ZeroVector },
			{ 0.15f, FVector(-4.f, 5.f, -8.f) },
			{ 0.28f, FVector(-7.f, 7.f, -12.f) },
			{ 0.48f, FVector(-4.f, 5.f, -9.f) },
			{ 0.72f, FVector(0.f, 0.f, 0.6f) },
			{ KeyedSeconds, FVector::ZeroVector },
		};
		const TKey<FVector> RifleTurn[] = { // Roll, pitch, yaw.
			{ 0.f, FVector::ZeroVector },
			{ 0.15f, FVector(10.f, -4.f, 5.f) },
			{ 0.28f, FVector(16.f, -8.f, 9.f) },
			{ 0.48f, FVector(10.f, -5.f, 5.f) },
			{ 0.72f, FVector(-1.f, 0.5f, 0.f) },
			{ KeyedSeconds, FVector::ZeroVector },
		};

		template <int32 Num>
		FPose EvaluateKeys(const TKey<FVector> (&HeldKeys)[Num], const TKey<FVector> (&FingerKeys)[Num], const TKey<FVector> (&PalmKeys)[Num],
			float Seconds, float ReleaseSeconds, float ThrowSeconds)
		{
			FPose Pose;
			if (Seconds <= 0.f || Seconds >= ThrowSeconds)
			{
				return Pose;
			}
			const bool bReleased = Seconds >= ReleaseSeconds;
			const float Time = bReleased
				? FMath::GetMappedRangeValueClamped(FVector2f(ReleaseSeconds, ThrowSeconds), FVector2f(KeyedReleaseSeconds, KeyedSeconds), Seconds)
				: Seconds / ReleaseSeconds * KeyedReleaseSeconds;

			Pose.RifleOffset = SampleFlowing(RifleOffset, Time);
			Pose.RifleTurn = ToRotator(SampleFlowing(RifleTurn, Time));

			const FVector Held = SampleFlowing(HeldKeys, Time);
			Pose.LeftHand.Weight = Sample(HandWeight, Time);
			Pose.LeftHand.Grip = HandAround(Held, SampleFlowing(FingerKeys, Time), SampleFlowing(PalmKeys, Time), 8.f, 7.f, true);
			Pose.LeftHand.ForearmDirection = FVector(-0.6f, -0.35f, -0.7f);
			Pose.LeftHand.Open = Sample(HandOpen, Time);
			Pose.TorsoTwist = Sample(BodyTwist, Time);

			Pose.bHoldingGrenade = !bReleased && Time >= GrabSeconds;
			Pose.Grenade = FTransform(Pose.LeftHand.Grip.GetRotation(), Held);
			return Pose;
		}
	}

	FPose Evaluate(float Seconds, float ReleaseSeconds, float ThrowSeconds)
	{
		return EvaluateKeys(HeldPosition, Fingers, Palm, Seconds, ReleaseSeconds, ThrowSeconds);
	}

	FPose EvaluateBody(float Seconds, float ReleaseSeconds, float ThrowSeconds)
	{
		return EvaluateKeys(BodyHeldPosition, BodyFingers, BodyPalm, Seconds, ReleaseSeconds, ThrowSeconds);
	}
}

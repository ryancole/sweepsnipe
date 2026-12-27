// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/LauncherAnimation.h"
#include "Player/AnimationKeys.h"

namespace SweepSnipe::LauncherAnimation
{
	using namespace AnimationKeys;
	using ReloadAnimation::FPose;

	namespace
	{
		/** On the tubes, where the left hand takes them: under the lower one, ahead of the housing. */
		const FVector TubesHeld(47.f, -4.9f, 8.3f);

		// ---- Reload keys, in seconds. The spent pair is out by 1.3, the fresh one starts in at 2.0 and is home at 2.6. ----

		const TKey<FVector> TubesOffset[] = {
			{ 0.55f, FVector::ZeroVector },
			{ 1.0f, FVector(62.f, 0.f, 0.f), EEase::Slam }, // Clear of the housing.
			{ 1.3f, FVector(70.f, -30.f, -75.f), EEase::Slam },
			{ 1.45f, FVector(66.f, -34.f, -75.f) },
			{ 1.95f, FVector(64.f, -1.f, -1.5f), EEase::Out },
			{ 2.08f, FVector(60.f, 0.f, 0.f) },
			{ 2.45f, FVector(9.f, 0.f, 0.f) },
			{ 2.6f, FVector::ZeroVector, EEase::Slam },
		};
		const TKey<FVector> TubesTurn[] = { // Roll, pitch, yaw.
			{ 1.0f, FVector::ZeroVector },
			{ 1.3f, FVector(0.f, -35.f, -10.f) },
			{ 1.45f, FVector(0.f, -30.f, -12.f) },
			{ 1.95f, FVector::ZeroVector },
		};
		const TKey<float> LeftHandWeight[] = { { 0.2f, 0.f }, { 0.5f, 1.f }, { 2.65f, 1.f }, { 3.0f, 0.f } };

		const TKey<FVector> ReloadOffset[] = {
			{ 0.f, FVector::ZeroVector },
			{ 0.4f, FVector(-4.f, -9.f, -3.f) },
			{ 0.6f, FVector(-6.f, -10.f, -3.f) },
			{ 1.0f, FVector(-10.f, -10.f, -4.f) }, // Pulled back off the tubes.
			{ 1.9f, FVector(-8.f, -10.f, -4.f) },
			{ 2.45f, FVector(-7.f, -9.f, -3.f) },
			{ 2.62f, FVector(-13.f, -8.f, -2.f) }, // Shoved by them locking in.
			{ 2.95f, FVector(-2.f, -2.f, -2.f) },
			{ 3.2f, FVector(0.f, 0.f, 0.5f) },
			{ KeyedReloadSeconds, FVector::ZeroVector },
		};
		const TKey<FVector> ReloadTurn[] = { // Roll, pitch, yaw. Muzzle up and in, to show the tubes.
			{ 0.f, FVector::ZeroVector },
			{ 0.4f, FVector(-10.f, 14.f, -16.f) },
			{ 1.0f, FVector(-12.f, 16.f, -20.f) },
			{ 1.9f, FVector(-12.f, 15.f, -20.f) },
			{ 2.45f, FVector(-11.f, 13.f, -18.f) },
			{ 2.62f, FVector(-9.f, 17.f, -15.f) },
			{ 2.95f, FVector(-2.f, 1.f, -3.f) },
			{ 3.2f, FVector(0.5f, -0.6f, 0.f) },
			{ KeyedReloadSeconds, FVector::ZeroVector },
		};

		// ---- A shot ----

		const TKey<FVector> ShotOffset[] = {
			{ 0.f, FVector::ZeroVector },
			{ 0.05f, FVector(-13.f, 1.f, 3.f), EEase::Out },
			{ 0.22f, FVector(-4.f, 0.f, 0.f) },
			{ 0.45f, FVector(-1.f, -0.5f, -0.8f) },
			{ ShotSeconds, FVector::ZeroVector },
		};
		const TKey<FVector> ShotTurn[] = {
			{ 0.f, FVector::ZeroVector },
			{ 0.05f, FVector(-1.f, 5.f, 0.5f), EEase::Out },
			{ 0.22f, FVector(2.f, 1.f, 0.f) },
			{ 0.45f, FVector(3.f, -0.8f, 0.f) }, // Rolled a little by the tubes stopping.
			{ ShotSeconds, FVector::ZeroVector },
		};
		const TKey<float> TubesSpin[] = { { 0.2f, 0.f }, { 0.52f, 180.f } };

		// ---- Changing weapons ----

		const TKey<FVector> SwitchOffset[] = { { 0.f, FVector::ZeroVector }, { 0.5f, FVector(-8.f, 6.f, -46.f) }, { 1.f, FVector::ZeroVector } };
		const TKey<FVector> SwitchTurn[] = { { 0.f, FVector::ZeroVector }, { 0.5f, FVector(12.f, -38.f, 10.f) }, { 1.f, FVector::ZeroVector } };

		/** Turned about the middle of the pair, wherever that has gone. */
		FTransform PlaceTubes(const FVector& Offset, const FRotator& Turn)
		{
			const FQuat Rotation = Turn.Quaternion();
			return FTransform(Rotation, TubesHeld - Rotation.RotateVector(TubesHeld) + Offset);
		}
	}

	FPose EvaluateReload(float Fraction)
	{
		const float Time = FMath::Clamp(Fraction, 0.f, 1.f) * KeyedReloadSeconds;
		FPose Pose;
		Pose.RifleOffset = SampleFlowing(ReloadOffset, Time);
		Pose.RifleTurn = ToRotator(SampleFlowing(ReloadTurn, Time));
		Pose.Magazine = PlaceTubes(Sample(TubesOffset, Time), ToRotator(Sample(TubesTurn, Time)));

		// The left hand goes with the tubes, cradling them from below.
		static const FTransform TubesGrip = HandAround(TubesHeld, FVector(0.35f, 0.9f, 0.1f), FVector(0.f, -0.1f, 1.f), 7.f, 3.f, true);
		Pose.LeftHand.Weight = Sample(LeftHandWeight, Time);
		Pose.LeftHand.Grip = TubesGrip * Pose.Magazine;
		Pose.LeftHand.ForearmDirection = FVector(-0.45f, -0.5f, -0.75f);
		Pose.LeftHand.Open = 0.5f * Pose.LeftHand.Weight;
		return Pose;
	}

	FPose EvaluateShot(float Seconds)
	{
		FPose Pose;
		if (Seconds <= 0.f || Seconds >= ShotSeconds)
		{
			return Pose;
		}
		Pose.RifleOffset = SampleFlowing(ShotOffset, Seconds);
		Pose.RifleTurn = ToRotator(SampleFlowing(ShotTurn, Seconds));
		// Half a turn looks the same as none, so there's nothing to remember afterwards.
		const FQuat Spin = FRotator(0.f, 0.f, Sample(TubesSpin, Seconds)).Quaternion();
		Pose.Magazine = FTransform(Spin, TubesAxis - Spin.RotateVector(TubesAxis));
		return Pose;
	}

	FSwitchPose EvaluateSwitch(float Fraction)
	{
		FSwitchPose Pose;
		Pose.Offset = Sample(SwitchOffset, Fraction);
		Pose.Turn = ToRotator(Sample(SwitchTurn, Fraction));
		return Pose;
	}
}

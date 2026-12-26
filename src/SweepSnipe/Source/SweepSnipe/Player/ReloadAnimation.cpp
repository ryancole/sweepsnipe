// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/ReloadAnimation.h"

namespace SweepSnipe::ReloadAnimation
{
	namespace
	{
		/** How a value gets to a key from the one before it. */
		enum class EEase : uint8
		{
			/** Starts and stops gently. */
			Smooth,
			/** Speeds up all the way and stops dead, as against a stop. */
			Slam,
			/** Leaves at once and slows down. */
			Out,
		};

		template <typename T>
		struct TKey
		{
			float Time;
			T Value;
			EEase Ease = EEase::Smooth;
		};

		template <typename T, int32 Num>
		T Sample(const TKey<T> (&Keys)[Num], float Time)
		{
			if (Time <= Keys[0].Time)
			{
				return Keys[0].Value;
			}
			for (int32 Index = 1; Index < Num; ++Index)
			{
				const TKey<T>& To = Keys[Index];
				if (Time < To.Time)
				{
					const TKey<T>& From = Keys[Index - 1];
					float Alpha = (Time - From.Time) / (To.Time - From.Time);
					switch (To.Ease)
					{
					case EEase::Smooth: Alpha = FMath::SmoothStep(0.f, 1.f, Alpha); break;
					case EEase::Slam: Alpha = Alpha * Alpha; break;
					case EEase::Out: Alpha = 1.f - FMath::Square(1.f - Alpha); break;
					}
					return FMath::Lerp(From.Value, To.Value, Alpha);
				}
			}
			return Keys[Num - 1].Value;
		}

		/** Like Sample, but flowing through the keys rather than stopping at each, and never overshooting them. */
		template <int32 Num>
		FVector SampleFlowing(const TKey<FVector> (&Keys)[Num], float Time)
		{
			auto Slope = [&Keys](int32 Index) // From a key to the next.
			{
				return (Keys[Index + 1].Value - Keys[Index].Value) / (Keys[Index + 1].Time - Keys[Index].Time);
			};
			auto Tangent = [&Slope](int32 Index)
			{
				FVector Result = FVector::ZeroVector;
				if (Index > 0 && Index < Num - 1)
				{
					const FVector In = Slope(Index - 1);
					const FVector Out = Slope(Index);
					for (int32 Axis = 0; Axis < 3; ++Axis)
					{
						// The harmonic mean, which keeps the curve between its keys. It turns round at a peak.
						Result[Axis] = In[Axis] * Out[Axis] > 0.0 ? 2.0 * In[Axis] * Out[Axis] / (In[Axis] + Out[Axis]) : 0.0;
					}
				}
				return Result;
			};
			for (int32 Index = 0; Index < Num - 1; ++Index)
			{
				const float Length = Keys[Index + 1].Time - Keys[Index].Time;
				if (Time < Keys[Index + 1].Time)
				{
					return FMath::CubicInterp(Keys[Index].Value, Tangent(Index) * Length, Keys[Index + 1].Value, Tangent(Index + 1) * Length, (Time - Keys[Index].Time) / Length);
				}
			}
			return Keys[Num - 1].Value;
		}

		// ---- The rifle's own shape (scripts/blender/create_rifle.py) ----

		/** The bolt turns about its body's axis. */
		const FVector BoltAxis(0.f, 0.55f, 5.2f);
		const FVector BoltKnob(7.7f, 9.f, 2.8f);
		const FVector MagazineMiddle(13.3f, 0.f, -11.5f);

		// ---- Keys, in seconds. The bolt opens by 0.25, the magazine is in by 0.80, the bolt is home at 1.0. ----

		/** Degrees the handle is lifted. */
		const TKey<float> BoltLift[] = { { 0.09f, 0.f }, { 0.14f, 20.f, EEase::Out }, { 0.95f, 20.f }, { 1.f, 0.f } };

		/** Cm the bolt is back. */
		const TKey<float> BoltBack[] = { { 0.13f, 0.f }, { 0.24f, 9.f, EEase::Slam }, { 0.84f, 9.f }, { 0.95f, 0.f, EEase::Slam } };

		/** The same after a shot: thrown back by the gas, shut by its spring. The handle isn't lifted. */
		const TKey<float> CycleBack[] = { { 0.f, 0.f }, { 0.05f, 9.f, EEase::Out }, { 0.08f, 9.f }, { BoltCycleSeconds, 0.f, EEase::Slam } };

		const TKey<FVector> CycleOffset[] = {
			{ 0.f, FVector::ZeroVector },
			{ 0.06f, FVector(-3.f, -5.f, 1.5f) },
			{ 0.11f, FVector(-2.5f, -5.5f, 1.5f) },
			{ BoltCycleSeconds, FVector(1.f, -4.f, 0.8f) },
			{ 0.27f, FVector(0.f, -0.3f, -0.4f) },
			{ ShotCycleSeconds, FVector::ZeroVector },
		};
		const TKey<FVector> CycleTurn[] = { // Roll, pitch, yaw.
			{ 0.f, FVector::ZeroVector },
			{ 0.06f, FVector(-15.f, 3.5f, -6.f) },
			{ 0.11f, FVector(-16.f, 3.5f, -6.f) },
			{ BoltCycleSeconds, FVector(-12.f, 0.5f, -4.f) },
			{ 0.27f, FVector(0.5f, -0.4f, 0.f) },
			{ ShotCycleSeconds, FVector::ZeroVector },
		};

		/** The old magazine leaves by the bottom of the view and the fresh one comes back up the same way: it stops short to line up, then is pushed home. */
		const TKey<FVector> MagazineOffset[] = {
			{ 0.29f, FVector::ZeroVector },
			{ 0.42f, FVector(1.f, -5.f, -34.f), EEase::Slam },
			{ 0.46f, FVector(1.f, -7.f, -34.f) },
			{ 0.63f, FVector(0.7f, -0.6f, -8.5f), EEase::Out },
			{ 0.69f, FVector(0.5f, 0.f, -7.f) },
			{ 0.76f, FVector::ZeroVector, EEase::Slam },
		};
		const TKey<FVector> MagazineTurn[] = { // Roll, pitch, yaw.
			{ 0.30f, FVector::ZeroVector },
			{ 0.42f, FVector(12.f, -10.f, 0.f) },
			{ 0.46f, FVector(-14.f, 16.f, -10.f) },
			{ 0.58f, FVector(-10.f, 12.f, -8.f) },
			{ 0.68f, FVector::ZeroVector },
		};

		const TKey<float> RightHandWeight[] = { { 0.f, 0.f }, { 0.1f, 1.f }, { 1.f, 1.f }, { 1.16f, 0.f } };
		const TKey<float> LeftHandWeight[] = { { 0.08f, 0.f }, { 0.27f, 1.f }, { 0.8f, 1.f }, { 1.f, 0.f } };

		/** The bolt side is turned toward the eye while the bolt moves, the magazine side for the swap. */
		const TKey<FVector> RifleOffset[] = {
			{ 0.f, FVector::ZeroVector },
			{ 0.12f, FVector(0.f, -8.f, 3.f) },
			{ 0.24f, FVector(-5.f, -11.f, 5.f) }, // Dragged back with the bolt.
			{ 0.36f, FVector(0.f, -5.f, 10.f) },
			{ 0.62f, FVector(0.f, -5.f, 11.f) },
			{ 0.69f, FVector(0.f, -5.f, 10.f) },
			{ 0.77f, FVector(0.f, -5.f, 13.5f) }, // Lifted by the magazine locking in.
			{ 0.87f, FVector(-2.5f, -10.f, 6.f) },
			{ 0.96f, FVector(3.f, -9.f, 4.f) }, // Shoved forward by the bolt.
			{ 1.12f, FVector(-0.5f, -0.5f, -1.2f) },
			{ 1.21f, FVector(0.f, 0.f, 0.3f) },
			{ KeyedSeconds, FVector::ZeroVector },
		};

		/** Roll (positive leans right, bringing the magazine toward the middle of the view), pitch, yaw. */
		const TKey<FVector> RifleTurn[] = {
			{ 0.f, FVector::ZeroVector },
			{ 0.12f, FVector(-22.f, 5.f, -10.f) },
			{ 0.24f, FVector(-28.f, 10.f, -12.f) },
			{ 0.36f, FVector(14.f, 8.f, -3.f) },
			{ 0.62f, FVector(16.f, 8.f, -3.f) },
			{ 0.69f, FVector(16.f, 7.f, -3.f) },
			{ 0.77f, FVector(12.f, 10.f, -3.f) },
			{ 0.87f, FVector(-24.f, 9.f, -11.f) },
			{ 0.96f, FVector(-22.f, 3.f, -9.f) },
			{ 1.12f, FVector(1.5f, -1.f, 0.f) },
			{ 1.21f, FVector(-0.4f, 0.3f, 0.f) },
			{ KeyedSeconds, FVector::ZeroVector },
		};

		/** From roll, pitch, yaw. */
		FRotator ToRotator(const FVector& Turn)
		{
			return FRotator(Turn.Y, Turn.Z, Turn.X);
		}

		/** Turns something about a point rather than the origin. */
		FTransform TurnAbout(const FVector& Point, const FQuat& Turn, const FVector& Offset)
		{
			return FTransform(Turn, Point - Turn.RotateVector(Point) + Offset);
		}

		/**
		 * A mannequin hand closed around Held. Fingers is the way they point before they curl, Palm the way it faces. The
		 * left hand bone's X runs to the fingers and its Y out of the back of the hand; the right hand's are the reverse.
		 */
		FTransform HandAround(const FVector& Held, FVector Fingers, FVector Palm, float FingerReach, float PalmReach, bool bLeft)
		{
			Fingers.Normalize();
			Palm = (Palm - Fingers * (Palm | Fingers)).GetSafeNormal();
			const float Side = bLeft ? 1.f : -1.f;
			return FTransform(FRotationMatrix::MakeFromXY(Fingers * Side, Palm * -Side).ToQuat(), Held - Fingers * FingerReach - Palm * PalmReach);
		}
	}

	FPose EvaluateShotCycle(float Seconds)
	{
		FPose Pose;
		Pose.RifleOffset = SampleFlowing(CycleOffset, Seconds);
		Pose.RifleTurn = ToRotator(SampleFlowing(CycleTurn, Seconds));
		Pose.Bolt.SetLocation(FVector(-Sample(CycleBack, Seconds), 0.f, 0.f));
		return Pose;
	}

	FPose Evaluate(float Fraction)
	{
		const float Time = FMath::Clamp(Fraction, 0.f, 1.f) * KeyedSeconds;

		FPose Pose;
		Pose.RifleOffset = SampleFlowing(RifleOffset, Time);
		Pose.RifleTurn = ToRotator(SampleFlowing(RifleTurn, Time));
		Pose.Bolt = TurnAbout(BoltAxis, FRotator(0.f, 0.f, -Sample(BoltLift, Time)).Quaternion(), FVector(-Sample(BoltBack, Time), 0.f, 0.f));
		Pose.Magazine = TurnAbout(MagazineMiddle, ToRotator(Sample(MagazineTurn, Time)).Quaternion(), Sample(MagazineOffset, Time));

		// Each hand moves with what it holds.
		static const FTransform KnobGrip = HandAround(BoltKnob, FVector(0.7f, -0.3f, 0.65f), FVector(0.1f, -0.9f, -0.4f), 8.f, 2.5f, false);
		static const FTransform MagazineGrip = HandAround(MagazineMiddle, FVector(0.9f, 0.3f, 0.1f), FVector(-0.2f, 1.f, 0.1f), 7.f, 5.f, true);

		Pose.RightHand.Weight = Sample(RightHandWeight, Time);
		Pose.RightHand.Grip = KnobGrip * Pose.Bolt;
		Pose.RightHand.ForearmDirection = FVector(-0.65f, 0.35f, -0.65f);
		Pose.LeftHand.Weight = Sample(LeftHandWeight, Time);
		Pose.LeftHand.Grip = MagazineGrip * Pose.Magazine;
		Pose.LeftHand.ForearmDirection = FVector(-0.5f, -0.5f, -0.7f);
		return Pose;
	}
}

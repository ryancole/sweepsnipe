// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** What the animations keyframed in code (ReloadAnimation, ThrowAnimation) are made with. */
namespace SweepSnipe::AnimationKeys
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

	/** From roll, pitch, yaw. */
	inline FRotator ToRotator(const FVector& Turn)
	{
		return FRotator(Turn.Y, Turn.Z, Turn.X);
	}

	/**
	 * A mannequin hand closed around Held. Fingers is the way they point before they curl, Palm the way it faces. The
	 * left hand bone's X runs to the fingers and its Y out of the back of the hand; the right hand's are the reverse.
	 */
	inline FTransform HandAround(const FVector& Held, FVector Fingers, FVector Palm, float FingerReach, float PalmReach, bool bLeft)
	{
		Fingers.Normalize();
		Palm = (Palm - Fingers * (Palm | Fingers)).GetSafeNormal();
		const float Side = bLeft ? 1.f : -1.f;
		return FTransform(FRotationMatrix::MakeFromXY(Fingers * Side, Palm * -Side).ToQuat(), Held - Fingers * FingerReach - Palm * PalmReach);
	}
}

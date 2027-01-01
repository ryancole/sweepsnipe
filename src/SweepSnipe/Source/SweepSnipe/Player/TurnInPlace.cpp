// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/TurnInPlace.h"

namespace
{
	/** A foot nearer than this to where it should be needn't step (degrees). */
	constexpr float CloseEnough = 8.f;

	/** Having stopped turning for a while, the feet come round from further than this to stand comfortably (degrees). */
	constexpr float Comfortable = 15.f;
	constexpr float SettleSeconds = 0.5f;
	constexpr float SettledRate = 10.f;

	/** A step takes this long in a slow turn and in a fast one (degrees per second). */
	constexpr float SlowStepSeconds = 0.3f;
	constexpr float FastStepSeconds = 0.15f;
	constexpr float SlowTurn = 60.f;
	constexpr float FastTurn = 360.f;

	/** In a turn that goes on, a foot comes down ahead of the body by as far as it turns in this long, up to a limit. */
	constexpr float LeadSeconds = 0.15f;
	constexpr float FurthestLead = 30.f;

	/** How high a foot is picked up in a full step, and in the smallest (cm). */
	constexpr float FullLift = 10.f;
	constexpr float LeastLift = 4.f;

	/** In a fast turn they start sooner, by as much as it turns in this long, or the second foot would be left too far behind. */
	constexpr float HurrySeconds = 0.08f;
	constexpr float MostHurry = 25.f;

	constexpr float RateSmoothing = 20.f;

	/** How quickly the feet go back to the animation once the body moves. */
	constexpr float ReleaseSpeed = 14.f;
}

namespace SweepSnipe::TurnInPlace
{
	void FTurn::StartStep(int32 Foot)
	{
		Stepping = Foot;
		StepFrom = Offsets[Foot];
		StepAlpha = 0.f;
		StepLift = FMath::GetMappedRangeValueClamped(FVector2f(CloseEnough, StartDegrees), FVector2f(LeastLift, FullLift), FMath::Abs(StepFrom));
	}

	void FTurn::ChooseStep()
	{
		const float Furthest = FMath::Max(FMath::Abs(Offsets[0]), FMath::Abs(Offsets[1]));
		const float Start = StartDegrees - FMath::Min(FMath::Abs(TurnRate) * HurrySeconds, MostHurry);
		if (Furthest > Start || (SettledSeconds > SettleSeconds && Furthest > Comfortable))
		{
			// Turning right, the feet are left behind, and the right one goes first: the legs never cross.
			const int32 First = Offsets[FMath::Abs(Offsets[1]) > FMath::Abs(Offsets[0]) ? 1 : 0] < 0.f ? 1 : 0;
			StartStep(FMath::Abs(Offsets[First]) > CloseEnough ? First : 1 - First);
		}
	}

	void FTurn::Update(float DeltaTime, float Heading, bool bStanding)
	{
		if (!bStarted)
		{
			bStarted = true;
			LastHeading = Heading;
		}
		const float Turned = FMath::FindDeltaAngleDegrees(LastHeading, Heading);
		LastHeading = Heading;
		if (DeltaTime > 0.f)
		{
			TurnRate = FMath::FInterpTo(TurnRate, Turned / DeltaTime, DeltaTime, RateSmoothing);
		}

		if (!bStanding)
		{
			Stepping = INDEX_NONE;
			SettledSeconds = 0.f;
			for (int32 Foot = 0; Foot < 2; ++Foot)
			{
				Offsets[Foot] = FMath::FInterpTo(Offsets[Foot], 0.f, DeltaTime, ReleaseSpeed);
				Feet[Foot].Lift = FMath::FInterpTo(Feet[Foot].Lift, 0.f, DeltaTime, ReleaseSpeed);
			}
		}
		else
		{
			SettledSeconds = FMath::Abs(TurnRate) < SettledRate ? SettledSeconds + DeltaTime : 0.f;
			for (float& Offset : Offsets)
			{
				Offset = FMath::Clamp(Offset - Turned, -FurthestDegrees, FurthestDegrees);
			}
			StepFrom = FMath::Clamp(StepFrom - Turned, -FurthestDegrees, FurthestDegrees);

			if (Stepping == INDEX_NONE)
			{
				ChooseStep();
			}
			for (int32 Foot = 0; Foot < 2; ++Foot)
			{
				if (Foot != Stepping)
				{
					Feet[Foot].Lift = FMath::FInterpTo(Feet[Foot].Lift, 0.f, DeltaTime, ReleaseSpeed); // Left over from a step that moving broke off.
				}
			}
			if (Stepping != INDEX_NONE)
			{
				const float Seconds = FMath::GetMappedRangeValueClamped(FVector2f(SlowTurn, FastTurn), FVector2f(SlowStepSeconds, FastStepSeconds), FMath::Abs(TurnRate));
				StepAlpha = FMath::Min(StepAlpha + DeltaTime / Seconds, 1.f);
				const float Lead = FMath::Clamp(TurnRate * LeadSeconds, -FurthestLead, FurthestLead);
				Offsets[Stepping] = FMath::Lerp(StepFrom, Lead, FMath::SmoothStep(0.f, 1.f, StepAlpha));
				Feet[Stepping].Lift = StepLift * FMath::Sin(UE_PI * StepAlpha);
				if (StepAlpha >= 1.f)
				{
					Feet[Stepping].Lift = 0.f;
					const int32 Other = 1 - Stepping;
					Stepping = INDEX_NONE;
					if (FMath::Abs(Offsets[Other]) > CloseEnough)
					{
						StartStep(Other);
					}
				}
			}
		}
		for (int32 Foot = 0; Foot < 2; ++Foot)
		{
			Feet[Foot].Yaw = FRotator::NormalizeAxis(Heading + Offsets[Foot]);
		}
	}
}

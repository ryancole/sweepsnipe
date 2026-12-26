// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/ShotTrailMath.h"
#include "Settings/SweepSnipeSettings.h"

namespace SweepSnipe::ShotTrail
{
	namespace
	{
		/** Near the eye, points are this fraction of their normal spacing, so the taper is smooth. */
		constexpr float NearScale = 0.1f;
		constexpr int32 SoftnessSteps = 3;
		/** The trail stays put where it touches a surface or another trail, and is free to drift this far from there. */
		constexpr float PinLengthCm = 150.f;
		/** From the muzzle it frees up over a longer stretch, so it doesn't sweep across the shooter's view. */
		constexpr float MuzzlePinLengthCm = 500.f;
		/** Smaller kinks on top of the main bends: how much shorter, and how much weaker. */
		constexpr float KinkLengthScale = 0.4f;
		constexpr float KinkStrength = 0.4f;

		/** Smooth noise, about -1 to 1, that changes direction about twice per wavelength. */
		float Wave(float Along, float Wavelength, float Phase)
		{
			return FMath::PerlinNoise1D(Along / FMath::Max(0.5f * Wavelength, 1.f) + Phase);
		}
	}

	FParams FParams::FromSettings(const USweepSnipeSettings& Settings)
	{
		FParams Params;
		Params.SpacingCm = Settings.TrailSpacingCm;
		Params.WidthCm = Settings.TrailWidthCm;
		Params.HoldSeconds = Settings.TrailHoldSeconds;
		Params.FadeSeconds = Settings.TrailFadeSeconds;
		Params.FadeVariation = Settings.TrailFadeVariation;
		Params.WarpCm = Settings.TrailWarpCm;
		Params.WarpWavelengthCm = Settings.TrailWarpWavelengthCm;
		Params.Spread = Settings.TrailSpread;
		Params.EmitSpeedCm = Settings.ProjectileSpeedCm();
		return Params;
	}

	TArray<FTrailPoint> BuildPoints(TConstArrayView<FVector> Path, const FParams& Params, FRandomStream& Random)
	{
		// Each trail reads its own stretches of the noise: three axes of bends, three of kinks, one of fade time.
		float Phase[7];
		for (float& Value : Phase)
		{
			Value = Random.FRandRange(0.f, 200.f);
		}

		TArray<FTrailPoint> Points;
		const float Spacing = FMath::Max(Params.SpacingCm, 1.f);
		float Travelled = 0.f; // Path length before the current leg.

		auto AddPoint = [&](const FVector& Position, float FromLegStart, float ToLegEnd)
		{
			const float Along = Travelled + FromLegStart;
			const bool bFromMuzzle = Params.NearLengthCm > 0.f;
			const float Near = bFromMuzzle ? FMath::Clamp(Along / Params.NearLengthCm, 0.f, 1.f) : 1.f;
			float Freedom = FMath::SmoothStep(0.f, PinLengthCm, FMath::Min(FromLegStart, ToLegEnd));
			if (bFromMuzzle)
			{
				Freedom *= FMath::Min(Along / MuzzlePinLengthCm, 1.f);
			}

			FVector3f Drift;
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				Drift[Axis] = Wave(Along, Params.WarpWavelengthCm, Phase[Axis])
					+ KinkStrength * Wave(Along, Params.WarpWavelengthCm * KinkLengthScale, Phase[3 + Axis]);
			}
			const float FadeNoise = FMath::Clamp(0.5f + 0.5f * Wave(Along, Params.WarpWavelengthCm, Phase[6]), 0.f, 1.f);

			FTrailPoint& Point = Points.AddDefaulted_GetRef();
			Point.Position = FVector3f(Position - Path[0]);
			Point.Drift = Drift * (Params.WarpCm * Freedom);
			Point.HalfWidth = 0.5f * FMath::Lerp(FMath::Min(Params.NearWidthCm, Params.WidthCm), Params.WidthCm, Near);
			Point.DelaySeconds = Along / FMath::Max(Params.EmitSpeedCm, 1.f);
			Point.FadeSeconds = FMath::Max(Params.FadeSeconds * (1.f - Params.FadeVariation * FadeNoise), 0.01f);
		};

		for (int32 Index = 0; Index + 1 < Path.Num(); ++Index)
		{
			const FVector Delta = Path[Index + 1] - Path[Index];
			const float LegLength = Delta.Size();
			if (LegLength < 1.f)
			{
				continue;
			}
			const FVector Axis = Delta / LegLength;
			Points.Reserve(Points.Num() + FMath::CeilToInt(LegLength / Spacing) + 2);
			if (Points.IsEmpty())
			{
				AddPoint(Path[Index], 0.f, LegLength);
			}
			for (float Along = 0.f; Along < LegLength;)
			{
				const float Near = Params.NearLengthCm > 0.f ? FMath::Clamp((Travelled + Along) / Params.NearLengthCm, 0.f, 1.f) : 1.f;
				Along = FMath::Min(Along + FMath::Max(Spacing * FMath::Lerp(NearScale, 1.f, Near), 1.f), LegLength);
				AddPoint(Path[Index] + Axis * Along, Along, LegLength - Along);
			}
			Travelled += LegLength;
		}
		return Points;
	}

	FPointState EvaluatePoint(const FTrailPoint& Point, const FParams& Params, float TrailAge)
	{
		const float FadeAge = FMath::Max(TrailAge - Point.DelaySeconds - Params.HoldSeconds, 0.f);
		// The bend runs on the whole trail's clock, not the point's own, so thin patches don't kink the line.
		const float Warp = FMath::Min(FadeAge / FMath::Max(Params.FadeSeconds, 0.01f), 1.f);

		FPointState State;
		State.Position = Point.Position + Point.Drift * Warp;
		State.HalfWidth = Point.HalfWidth * FMath::Lerp(1.f, FMath::Max(Params.Spread, 1.f), Warp);
		State.Alpha = 1.f - FMath::SmoothStep(0.f, Point.FadeSeconds, FadeAge);
		return State;
	}

	float TrailDuration(TConstArrayView<FTrailPoint> Points, const FParams& Params)
	{
		float Duration = 0.f;
		for (const FTrailPoint& Point : Points)
		{
			Duration = FMath::Max(Duration, Point.DelaySeconds + Params.HoldSeconds + Point.FadeSeconds);
		}
		return Duration;
	}

	float LodSoftness(float Distance, float LodDistance)
	{
		if (LodDistance <= 0.f || Distance < LodDistance)
		{
			return 0.f;
		}
		return FMath::Min(1 + FMath::FloorToInt(FMath::Log2(Distance / LodDistance)), SoftnessSteps) / float(SoftnessSteps);
	}
}

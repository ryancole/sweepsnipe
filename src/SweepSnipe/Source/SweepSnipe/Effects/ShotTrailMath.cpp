// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/ShotTrailMath.h"
#include "Settings/SweepSnipeSettings.h"

namespace SweepSnipe::ShotTrail
{
	namespace
	{
		/** Near the eye, sprites are this fraction of their normal spacing and length, so the taper is smooth. */
		constexpr float NearScale = 0.1f;
		constexpr int32 SoftnessSteps = 3;
	}

	FParams FParams::FromSettings(const USweepSnipeSettings& Settings)
	{
		FParams Params;
		Params.SpacingCm = Settings.TrailSpacingCm;
		Params.LengthCm = Settings.TrailSpriteLengthCm;
		Params.WidthCm = Settings.TrailSpriteWidthCm;
		Params.SpacingJitter = Settings.TrailSpacingJitter;
		Params.OffsetJitterCm = Settings.TrailOffsetJitterCm;
		Params.LifetimeSeconds = Settings.TrailLifetimeSeconds;
		Params.LifetimeVariation = Settings.TrailLifetimeVariation;
		Params.EmitSpeedCm = Settings.ProjectileSpeedCm();
		return Params;
	}

	TArray<FPuff> BuildPuffs(TConstArrayView<FVector> Path, const FParams& Params, FRandomStream& Random)
	{
		TArray<FPuff> Puffs;
		const float Spacing = FMath::Max(Params.SpacingCm, 1.f);
		float Travelled = 0.f; // Path length before the current leg.
		for (int32 Index = 0; Index + 1 < Path.Num(); ++Index)
		{
			const FVector Delta = Path[Index + 1] - Path[Index];
			const float LegLength = Delta.Size();
			if (LegLength < 1.f)
			{
				continue;
			}
			const FVector Axis = Delta / LegLength;
			const FVector LegStart = Path[Index] - Path[0];
			FVector Side;
			FVector Up;
			Axis.FindBestAxisVectors(Side, Up);
			Puffs.Reserve(Puffs.Num() + FMath::CeilToInt(LegLength / Spacing) + 1);

			for (float Along = 0.f; Along < LegLength;)
			{
				const float Near = Params.NearLengthCm > 0.f ? FMath::Clamp((Travelled + Along) / Params.NearLengthCm, 0.f, 1.f) : 1.f;
				const float Scale = FMath::Lerp(NearScale, 1.f, Near);
				const float Step = FMath::Min(Spacing * Scale, LegLength - Along);
				const float HalfLength = 0.5f * FMath::Min(Params.LengthCm * Scale, LegLength);

				// Stay inside the leg, so no smoke pokes through the wall the bullet hit.
				const float Jitter = Random.FRandRange(-1.f, 1.f) * Params.SpacingJitter * Step;
				const float Center = FMath::Clamp(Along + 0.5f * Step + Jitter, HalfLength, LegLength - HalfLength);
				const float OffsetSide = Random.FRandRange(-1.f, 1.f) * Params.OffsetJitterCm * Near;
				const float OffsetUp = Random.FRandRange(-1.f, 1.f) * Params.OffsetJitterCm * Near;

				FPuff& Puff = Puffs.AddDefaulted_GetRef();
				Puff.Position = FVector3f(LegStart + Axis * Center + Side * OffsetSide + Up * OffsetUp);
				Puff.Axis = FVector3f(Axis);
				Puff.HalfLength = HalfLength;
				Puff.HalfWidth = 0.5f * FMath::Lerp(FMath::Min(Params.NearWidthCm, Params.WidthCm), Params.WidthCm, Near);
				Puff.FadeDelaySeconds = (Travelled + Along) / FMath::Max(Params.EmitSpeedCm, 1.f);
				Puff.LifetimeSeconds = FMath::Max(Params.LifetimeSeconds * (1.f + Random.FRandRange(-1.f, 1.f) * Params.LifetimeVariation), 0.01f);
				Along += FMath::Max(Step, 0.1f);
			}
			Travelled += LegLength;
		}
		return Puffs;
	}

	float PuffAlpha(const FPuff& Puff, float TrailAge, float StepSeconds)
	{
		const float Age = StepSeconds > 0.f ? FMath::FloorToFloat(TrailAge / StepSeconds + UE_KINDA_SMALL_NUMBER) * StepSeconds : TrailAge;
		return FMath::Clamp(1.f - (Age - Puff.FadeDelaySeconds) / Puff.LifetimeSeconds, 0.f, 1.f);
	}

	float TrailDuration(TConstArrayView<FPuff> Puffs)
	{
		float Duration = 0.f;
		for (const FPuff& Puff : Puffs)
		{
			Duration = FMath::Max(Duration, Puff.FadeDelaySeconds + Puff.LifetimeSeconds);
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

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class USweepSnipeSettings;

/** The sniper trail as data: a chain of separate smoke sprites along a bullet's path. No rendering, no world. */
namespace SweepSnipe::ShotTrail
{
	/** One sprite. It never moves; it only fades, on its own clock. */
	struct FPuff
	{
		/** Centre, relative to the trail's origin (cm). */
		FVector3f Position = FVector3f::ZeroVector;
		/** Direction of travel, which the sprite is stretched along. */
		FVector3f Axis = FVector3f::ForwardVector;
		float HalfLength = 0.f;
		float HalfWidth = 0.f;
		/** Age of the trail when this sprite starts to fade: when the bullet would have reached it. */
		float FadeDelaySeconds = 0.f;
		float LifetimeSeconds = 1.f;
	};

	struct FParams
	{
		/** Distance between sprite centres, and each sprite's length. Longer than the spacing means they overlap. */
		float SpacingCm = 80.f;
		float LengthCm = 120.f;
		float WidthCm = 5.f;
		/** How far a sprite may sit off its place: along the path as a fraction of the spacing, and across it in cm. */
		float SpacingJitter = 0.2f;
		float OffsetJitterCm = 0.6f;
		float LifetimeSeconds = 1.5f;
		/** Each sprite's lifetime varies by up to this fraction either way, which is what breaks the trail up. */
		float LifetimeVariation = 0.35f;
		/** Speed at which the bullet lays sprites down (cm/s). */
		float EmitSpeedCm = 365760.f;
		/** Next to the shooter's eye the trail starts this thin and reaches full size after NearLengthCm. 0 disables. */
		float NearLengthCm = 0.f;
		float NearWidthCm = 0.6f;

		static FParams FromSettings(const USweepSnipeSettings& Settings);
	};

	/** Sprites along Path, relative to Path[0]. It turns corners at ricochets. */
	SWEEPSNIPE_API TArray<FPuff> BuildPuffs(TConstArrayView<FVector> Path, const FParams& Params, FRandomStream& Random);

	/** Opacity from 1 to 0, linear over the sprite's own lifetime. TrailAge moves in whole steps of StepSeconds. */
	SWEEPSNIPE_API float PuffAlpha(const FPuff& Puff, float TrailAge, float StepSeconds);

	/** Age at which the last sprite is gone. */
	SWEEPSNIPE_API float TrailDuration(TConstArrayView<FPuff> Puffs);

	/** Edge softness from 0 (near) to 1 (far), in discrete steps: one more each time the distance doubles past LodDistance. */
	SWEEPSNIPE_API float LodSoftness(float Distance, float LodDistance);
}

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class USweepSnipeSettings;

/**
 * The sniper trail as data: points along a bullet's path, joined into one ribbon of smoke. No rendering, no world.
 * It holds as a solid straight line, then bends out of shape and fades at the same time, like a contrail in the wind.
 */
namespace SweepSnipe::ShotTrail
{
	/** One point of the ribbon. */
	struct FTrailPoint
	{
		/** Where the bullet passed, relative to the trail's origin (cm). */
		FVector3f Position = FVector3f::ZeroVector;
		/** How far the wind has carried this point by the end of the fade. Neighbours are carried alike, so the line bends. */
		FVector3f Drift = FVector3f::ZeroVector;
		float HalfWidth = 0.f;
		/** Age of the trail when the bullet would have reached this point. */
		float DelaySeconds = 0.f;
		/** Time this point takes to fade. Varies smoothly along the trail, so it thins out in patches. */
		float FadeSeconds = 1.f;
	};

	struct FParams
	{
		float SpacingCm = 25.f;
		float WidthCm = 5.f;
		/** Time the trail stays solid and straight, then the time it takes to bend and fade away. */
		float HoldSeconds = 0.5f;
		float FadeSeconds = 2.f;
		/** Points fade up to this fraction sooner than FadeSeconds. */
		float FadeVariation = 0.35f;
		/** Roughly the furthest a point drifts, and the length of the bends along the path. */
		float WarpCm = 80.f;
		float WarpWavelengthCm = 500.f;
		/** Width at the end of the fade, as a multiple of the starting width. */
		float Spread = 2.5f;
		/** Speed at which the bullet lays the trail down (cm/s). */
		float EmitSpeedCm = 365760.f;
		/** Next to the shooter's eye the trail starts this thin and reaches full size after NearLengthCm. 0 disables. */
		float NearLengthCm = 0.f;
		float NearWidthCm = 0.6f;

		static FParams FromSettings(const USweepSnipeSettings& Settings);
	};

	/** A point as it looks at some age. */
	struct FPointState
	{
		FVector3f Position = FVector3f::ZeroVector;
		float HalfWidth = 0.f;
		/** 1 while the trail holds, down to 0. */
		float Alpha = 0.f;
	};

	/** Points along Path, relative to Path[0]. It turns corners at ricochets. */
	SWEEPSNIPE_API TArray<FTrailPoint> BuildPoints(TConstArrayView<FVector> Path, const FParams& Params, FRandomStream& Random);

	SWEEPSNIPE_API FPointState EvaluatePoint(const FTrailPoint& Point, const FParams& Params, float TrailAge);

	/** Age at which the whole trail is gone. */
	SWEEPSNIPE_API float TrailDuration(TConstArrayView<FTrailPoint> Points, const FParams& Params);

	/** Edge softness from 0 (near) to 1 (far), in discrete steps: one more each time the distance doubles past LodDistance. */
	SWEEPSNIPE_API float LodSoftness(float Distance, float LodDistance);
}

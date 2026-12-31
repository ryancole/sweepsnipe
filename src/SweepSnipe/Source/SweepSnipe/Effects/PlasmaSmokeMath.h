// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * The smoke of grenades and rockets: puffs whose whole life is worked out from how they start, so nothing simulates them.
 * No engine objects, so it can be tested alone. Distances are centimetres, times seconds.
 */
namespace SweepSnipe::PlasmaSmoke
{
	struct FPuff
	{
		FVector3f Position = FVector3f::ZeroVector;
		FVector3f Velocity = FVector3f::ZeroVector;
		/** How quickly it loses its velocity (per second). */
		float Drag = 3.f;
		/** Steady upward drift, or downward if negative. */
		float Rise = 0.f;
		/** On the clock of whoever draws it. */
		float BirthTime = 0.f;
		float Lifetime = 1.f;
		float StartRadius = 5.f;
		float EndRadius = 10.f;
		/** Radians, and radians per second. */
		float Angle = 0.f;
		float Spin = 0.f;
		FLinearColor StartColor = FLinearColor::White;
		FLinearColor EndColor = FLinearColor::Black;
		float Opacity = 1.f;
		/** Picks which billow it looks like. */
		int32 Shape = 0;
	};

	/** A puff at one moment. */
	struct FPuffState
	{
		FVector3f Position = FVector3f::ZeroVector;
		float Radius = 0.f;
		float Angle = 0.f;
		FLinearColor Color = FLinearColor::Black;
		/** 0 before it's born and once it's gone. */
		float Opacity = 0.f;
	};

	SWEEPSNIPE_API FPuffState Evaluate(const FPuff& Puff, float Time);

	/** Everywhere a puff will ever be. */
	SWEEPSNIPE_API FBox3f Reach(const FPuff& Puff);

	/** The cloud of an explosion at the origin that fills about Radius: a flash, billows that thicken into smoke, and streaking sparks. */
	SWEEPSNIPE_API TArray<FPuff> BuildExplosion(float Radius, float Seconds, const FLinearColor& Color, FRandomStream& Random);

	/** One puff of the trail a rocket flying along Direction leaves at Position: pale grey smoke that swells and hangs for about Seconds. Thickness (0..1) makes it smaller, fainter and shorter-lived. */
	SWEEPSNIPE_API FPuff MakeTrailPuff(const FVector3f& Position, const FVector3f& Direction, float Seconds, float Thickness, float Time, FRandomStream& Random);

	/** Fire out of a muzzle at the origin, firing along Direction. Gone within a tenth of a second, so it doesn't hide the target. Speed (cm/s) is the fastest fire's: how far it reaches. */
	SWEEPSNIPE_API TArray<FPuff> BuildMuzzleFlash(const FVector3f& Direction, float Speed, FRandomStream& Random);

	/** The smoke thrown out behind a launcher as it fires, at the origin of a rocket leaving along Direction. */
	SWEEPSNIPE_API TArray<FPuff> BuildBackblast(const FVector3f& Direction, FRandomStream& Random);

	/** One wisp curling off a grenade of this size at Position. */
	SWEEPSNIPE_API FPuff MakeWisp(const FVector3f& Position, float GrenadeRadius, const FLinearColor& Color, float Time, FRandomStream& Random);
}

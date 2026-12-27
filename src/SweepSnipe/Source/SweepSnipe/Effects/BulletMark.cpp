// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/BulletMark.h"
#include "Settings/SweepSnipeSettings.h"

namespace
{
	/** Marks vary in size by this much either way. */
	constexpr float MarkSizeVariation = 0.15f;
}

void ABulletMark::Place(UWorld* World, const FVector& Location, const FVector& Normal)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const float Size = Settings.BulletMarkSizeCm * FMath::FRandRange(1.f - MarkSizeVariation, 1.f + MarkSizeVariation);
	PlaceMark(World, StaticClass(), Location, Normal, Settings.BulletMarkMaterial, Size, Settings.MaxBulletMarks);
}

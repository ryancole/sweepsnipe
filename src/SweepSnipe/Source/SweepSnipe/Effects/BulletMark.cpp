// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/BulletMark.h"
#include "Effects/Surface.h"
#include "Settings/SweepSnipeSettings.h"

namespace
{
	/** Marks vary in size by this much either way. */
	constexpr float MarkSizeVariation = 0.15f;
}

void ABulletMark::Place(UWorld* World, const FVector& Location, const FVector& Normal, ESurface Surface)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const FSurfaceImpact& Impact = SweepSnipe::GetBulletImpact(Surface);
	const float Size = Settings.BulletMarkSizeCm * Impact.MarkScale * FMath::FRandRange(1.f - MarkSizeVariation, 1.f + MarkSizeVariation);
	PlaceMark(World, StaticClass(), Location, Normal, Impact.Mark, Size, Settings.MaxBulletMarks);
}

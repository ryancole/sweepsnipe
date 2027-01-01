// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

enum class ESurface : uint8;
struct FSoftObjectPath;
struct FSurfaceImpact;

/**
 * What the maps are made of. Their materials say, and so does each triangle of the plain meshes that bullets hit, both by
 * scripts/editor/set_surfaces.py: see etc/design/surfaces.md. Only for what's seen and heard.
 */
namespace SweepSnipe
{
	/** At a place on the map, which faces Normal there. ReachCm: how far off the place may be, either way. Looked up on each machine, so nobody has to be sent it and replays from before have it too. */
	SWEEPSNIPE_API ESurface FindSurface(const UWorld& World, const FVector& Location, const FVector& Normal, double ReachCm = 10.0);

	/** What a bullet does there. Stone's, where the settings have nothing for it. */
	SWEEPSNIPE_API const FSurfaceImpact& GetBulletImpact(ESurface Surface);

	/** What a footstep sounds like there, to cycle through. Stone's, where the settings have nothing for it. */
	SWEEPSNIPE_API TConstArrayView<FSoftObjectPath> GetFootsteps(ESurface Surface);
}

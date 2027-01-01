// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

enum class ESurface : uint8;
struct FSurfaceImpact;

/**
 * What the maps are made of. Their materials say, and so does each triangle of the plain meshes that bullets hit, both by
 * scripts/editor/set_surfaces.py: see etc/design/surfaces.md. Only for what's seen and heard.
 */
namespace SweepSnipe
{
	/** At a place where a bullet hit the map, which faces Normal there. Looked up on each machine, so nobody has to be sent it and replays from before have it too. */
	SWEEPSNIPE_API ESurface FindSurface(const UWorld& World, const FVector& Location, const FVector& Normal);

	/** What a bullet does there. Stone's, where the settings have nothing for it. */
	SWEEPSNIPE_API const FSurfaceImpact& GetBulletImpact(ESurface Surface);
}

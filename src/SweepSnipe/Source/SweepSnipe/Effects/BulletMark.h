// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Effects/SurfaceMark.h"
#include "BulletMark.generated.h"

/** The hole a bullet leaves in a wall or the ground. */
UCLASS(NotPlaceable, Transient)
class SWEEPSNIPE_API ABulletMark : public ASurfaceMark
{
	GENERATED_BODY()

public:
	/** Mark the surface at Location, facing Normal. The oldest mark goes once there are more than MaxBulletMarks. */
	static void Place(UWorld* World, const FVector& Location, const FVector& Normal);
};

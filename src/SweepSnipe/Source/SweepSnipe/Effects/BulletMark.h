// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BulletMark.generated.h"

class UDecalComponent;

/**
 * The hole a bullet leaves in a wall or the ground: a decal that stays until newer marks push it out. Purely cosmetic:
 * each client places its own, so it isn't replicated and never exists on a dedicated server.
 */
UCLASS(NotPlaceable, Transient)
class SWEEPSNIPE_API ABulletMark : public AActor
{
	GENERATED_BODY()

public:
	ABulletMark();

	/** Mark the surface at Location, facing Normal. The oldest mark goes once there are more than MaxBulletMarks. */
	static void Place(UWorld* World, const FVector& Location, const FVector& Normal);

private:
	UPROPERTY(VisibleAnywhere, Category = "Bullet Mark")
	TObjectPtr<UDecalComponent> Decal;

	/** Counts up by one per mark, so the lowest is the oldest. */
	uint64 Order = 0;
};

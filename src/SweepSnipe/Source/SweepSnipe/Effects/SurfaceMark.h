// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SurfaceMark.generated.h"

class UDecalComponent;
class UMaterialInterface;

/**
 * Something left on a wall or the ground: a decal that stays until newer ones of its kind push it out. Purely cosmetic:
 * each client places its own, so it isn't replicated and never exists on a dedicated server.
 */
UCLASS(Abstract, NotPlaceable, Transient)
class SWEEPSNIPE_API ASurfaceMark : public AActor
{
	GENERATED_BODY()

public:
	ASurfaceMark();

protected:
	/** Mark the surface at Location, facing Normal. The oldest mark of exactly this class goes once there are more than MaxMarks. */
	static ASurfaceMark* PlaceMark(UWorld* World, TSubclassOf<ASurfaceMark> Class, const FVector& Location, const FVector& Normal,
		const FSoftObjectPath& MaterialPath, float SizeCm, int32 MaxMarks);

	UPROPERTY(VisibleAnywhere, Category = "Surface Mark")
	TObjectPtr<UDecalComponent> Decal;

private:
	/** Counts up by one per mark, so the lowest is the oldest. */
	uint64 Order = 0;
};

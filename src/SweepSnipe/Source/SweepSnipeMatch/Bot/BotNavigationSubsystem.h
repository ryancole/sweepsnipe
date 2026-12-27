// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "Subsystems/WorldSubsystem.h"
#include "BotNavigationSubsystem.generated.h"

class ANavigationData;
class UBoxComponent;
class UNavigationSystemV1;

/** The space the navmesh covers: a box set in code, since a volume's own brush can only be shaped in the editor. */
UCLASS(NotPlaceable, Transient)
class ABotNavigationBounds : public ANavMeshBoundsVolume
{
	GENERATED_BODY()

public:
	ABotNavigationBounds(const FObjectInitializer& ObjectInitializer);

	UPROPERTY()
	TObjectPtr<UBoxComponent> Box;
};

/**
 * Where bots can walk. Maps hold no navigation data: the first bot has it built from the level's collision, on the
 * server, so every map works for bots as it is and matches without bots don't pay for it.
 */
UCLASS()
class SWEEPSNIPEMATCH_API UBotNavigationSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	/** Start building, if it hasn't. Takes a moment, in the background. */
	void Build();

	/** Built, or given up on. */
	bool IsReady();

	/** Points along the ground to walk to in turn, as near To as can be reached. Empty if there's no way. */
	bool FindPath(const FVector& From, const FVector& To, TArray<FVector>& OutPoints) const;

	/** Whether paths can start from a point on the ground. */
	bool IsWalkable(const FVector& Point) const;

	/** A random spot on the ground within Radius of Center. */
	bool RandomPoint(const FVector& Center, float Radius, FVector& OutPoint) const;

	/** Whether someone can walk straight from one point to another without falling off or bumping into anything. */
	bool CanWalkStraight(const FVector& From, const FVector& To) const;

private:
	UNavigationSystemV1* GetNavigation() const;
	ANavigationData* GetNavData() const;
	bool Project(const FVector& Point, FVector& OutPoint) const;

	double BuildStartTime = -1.0;
	bool bReady = false;
};

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Effects/SurfaceMark.h"
#include "GameFramework/Actor.h"
#include "Blood.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialBillboardComponent;
class UMaterialInstanceDynamic;

/** Where a drop of blood landed on a wall or the ground. */
UCLASS(NotPlaceable, Transient)
class SWEEPSNIPE_API ABloodStain : public ASurfaceMark
{
	GENERATED_BODY()

public:
	/** Stain the surface at Location, facing Normal. The oldest stain goes once there are more than MaxBloodStains. */
	static void Place(UWorld* World, const FVector& Location, const FVector& Normal);
};

/**
 * The blood from one hit: a puff of mist, and drops that fall, some leaving stains where they land. Purely cosmetic, like
 * ASurfaceMark.
 */
UCLASS(NotPlaceable, Transient)
class SWEEPSNIPE_API ABloodSpray : public AActor
{
	GENERATED_BODY()

public:
	ABloodSpray();

	/** Bleed at Location from a hit going along Direction. Most of it carries on that way, the rest sprays back. */
	static void Burst(UWorld* World, const FVector& Location, const FVector& Direction);

	virtual void Tick(float DeltaSeconds) override;

private:
	struct FDrop
	{
		FVector Position = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		float Size = 0.f;
		bool bStains = false;
		bool bLanded = false;
	};

	void MoveDrops(float DeltaSeconds);
	void DrawMist();

	UPROPERTY(VisibleAnywhere, Category = "Blood")
	TObjectPtr<UInstancedStaticMeshComponent> DropMesh;

	UPROPERTY(VisibleAnywhere, Category = "Blood")
	TObjectPtr<UMaterialBillboardComponent> Mist;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MistMaterial;

	TArray<FDrop> Drops;
	float Age = 0.f;
};

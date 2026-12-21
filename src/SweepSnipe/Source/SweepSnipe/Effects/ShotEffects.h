// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShotEffects.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;

/** A placeholder effect: a coloured engine shape that shrinks and fades out. No collision. Client-only. */
UCLASS(NotPlaceable, Transient)
class SWEEPSNIPE_API AShotEffectActor : public AActor
{
	GENERATED_BODY()

public:
	AShotEffectActor();

	void Setup(UStaticMesh* Mesh, const FLinearColor& Color, float InLifetime, bool bShrinkWidthOnly, float LightIntensity);

	/** A trail segment: keeps its length, fades out through the material's Opacity and widens by WidthGrowth times. */
	void SetupTrail(UStaticMesh* Mesh, UMaterialInterface* TrailMaterial, const FLinearColor& Color, float InLifetime, float InStartOpacity, float InWidthGrowth);

	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> MeshComponent;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Light;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material;

	FVector StartScale = FVector::OneVector;
	float Lifetime = 0.1f;
	float Age = 0.f;
	float StartLightIntensity = 0.f;
	bool bShrinkWidthOnly = false;
	bool bTrail = false;
	float StartOpacity = 1.f;
	float WidthGrowth = 1.f;
};

/** Placeholder shot effects. Each does nothing on a dedicated server. */
namespace ShotEffects
{
	/** Where the bullet visibly leaves the rifle, for a shot from the eye at Origin along Direction. */
	SWEEPSNIPE_API FVector MuzzleLocation(const FVector& Origin, const FVector& Direction);

	/**
	 * A lingering trail along a bullet's path (one segment per pair of points, so it follows ricochets).
	 * With bFromMuzzle, Path[0] is the shooter's eye and the trail starts at the muzzle instead.
	 */
	SWEEPSNIPE_API void SpawnTrail(UWorld* World, TConstArrayView<FVector> Path, bool bFromMuzzle);
	SWEEPSNIPE_API void SpawnWorldImpact(UWorld* World, const FVector& Location, const FVector& Normal);
	SWEEPSNIPE_API void SpawnBlood(UWorld* World, const FVector& Location, const FVector& Normal);
	SWEEPSNIPE_API void SpawnMuzzleFlash(UWorld* World, const FVector& Location, const FVector& Direction);
}

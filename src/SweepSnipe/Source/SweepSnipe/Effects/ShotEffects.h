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

	void Setup(UStaticMesh* Mesh, const FLinearColor& Color, float InLifetime, bool bShrinkWidthOnly, float LightIntensity, float LightRadius = 600.f);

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
};

/** Placeholder shot effects. Each does nothing on a dedicated server. */
namespace ShotEffects
{
	/** Where the bullet visibly leaves the rifle, for a shot from the eye at Origin along Direction. */
	SWEEPSNIPE_API FVector MuzzleLocation(const FVector& Origin, const FVector& Direction);

	/**
	 * A smoke trail along a bullet's path, ricochets included: a ribbon that grows at the bullet's speed, holds, then bends and fades (see ShotTrail.h).
	 * With bFromMuzzle, Path[0] is the shooter's eye and the trail starts at the muzzle instead. Without it, the path is a tick
	 * of a projectile's flight, past the hitscan range.
	 */
	SWEEPSNIPE_API void SpawnTrail(UWorld* World, TConstArrayView<FVector> Path, bool bFromMuzzle);
	/** A puff where a bullet hits or bounces off the world, and the mark it leaves there (see BulletMark.h). */
	SWEEPSNIPE_API void SpawnWorldImpact(UWorld* World, const FVector& Location, const FVector& Normal);
	SWEEPSNIPE_API void SpawnMuzzleFlash(UWorld* World, const FVector& Location, const FVector& Direction);

	/** A flash and a cloud of glowing smoke that fills about Radius, then thins out over Seconds. */
	SWEEPSNIPE_API void SpawnExplosion(UWorld* World, const FVector& Location, float Radius, float Seconds, const FLinearColor& Color);

	/** Smoke out of the back of a rocket launcher whose muzzle is at Location, as it fires along Direction. */
	SWEEPSNIPE_API void SpawnBackblast(UWorld* World, const FVector& Location, const FVector& Direction);
}

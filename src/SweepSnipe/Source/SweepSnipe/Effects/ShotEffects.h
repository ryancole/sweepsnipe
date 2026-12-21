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
	SWEEPSNIPE_API void SpawnTracer(UWorld* World, const FVector& From, const FVector& To);
	SWEEPSNIPE_API void SpawnWorldImpact(UWorld* World, const FVector& Location, const FVector& Normal);
	SWEEPSNIPE_API void SpawnBlood(UWorld* World, const FVector& Location, const FVector& Normal);
	SWEEPSNIPE_API void SpawnMuzzleFlash(UWorld* World, const FVector& Location, const FVector& Direction);
}

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "Effects/ShotTrailMath.h"
#include "GameFramework/Actor.h"
#include "ShotTrail.generated.h"

/**
 * Draws a bullet's smoke trail: a chain of separate camera-facing sprites that fade one by one.
 * Sprites are fixed once laid; the scene proxy works out fade, facing and distance LOD for each view as it draws,
 * so nothing ticks and every view (scope capture included) sees them face-on.
 */
UCLASS(NotBlueprintable, Transient)
class SWEEPSNIPE_API UShotTrailComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UShotTrailComponent();

	void SetPuffs(TArray<SweepSnipe::ShotTrail::FPuff> InPuffs, UMaterialInterface* InMaterial);

	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
	virtual int32 GetNumMaterials() const override { return 1; }
	virtual UMaterialInterface* GetMaterial(int32 ElementIndex) const override { return ElementIndex == 0 ? Material : nullptr; }
	virtual void GetUsedMaterials(TArray<UMaterialInterface*>& OutMaterials, bool bGetDebugMaterials = false) const override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> Material;

	TArray<SweepSnipe::ShotTrail::FPuff> Puffs;
	FBox LocalBox = FBox(ForceInit);
	double StartTime = 0.0;
};

/** Holds one trail and removes itself when the last sprite is gone. Client-only. */
UCLASS(NotPlaceable, Transient)
class SWEEPSNIPE_API AShotTrailActor : public AActor
{
	GENERATED_BODY()

public:
	AShotTrailActor();

	void Setup(TArray<SweepSnipe::ShotTrail::FPuff> Puffs, UMaterialInterface* Material);

private:
	UPROPERTY(VisibleAnywhere, Category = "Trail")
	TObjectPtr<UShotTrailComponent> Trail;
};

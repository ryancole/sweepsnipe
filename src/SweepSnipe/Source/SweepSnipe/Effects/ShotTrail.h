// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "Effects/ShotTrailMath.h"
#include "GameFramework/Actor.h"
#include "ShotTrail.generated.h"

/**
 * Draws a bullet's smoke trail: one camera-facing ribbon that grows behind the bullet, holds straight, then bends and fades (see ShotTrailMath.h).
 * The scene proxy works out shape, fade, facing and distance LOD for each view as it draws, so nothing ticks and every
 * view (scope capture included) sees it face-on.
 */
UCLASS(NotBlueprintable, Transient)
class SWEEPSNIPE_API UShotTrailComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UShotTrailComponent();

	void SetPoints(TArray<SweepSnipe::ShotTrail::FTrailPoint> InPoints, const SweepSnipe::ShotTrail::FParams& InParams, UMaterialInterface* InMaterial);

	/** End the trail this far along it (cm), leaving the smoke up to there as it is. */
	void EndAt(float AlongCm);

	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
	virtual int32 GetNumMaterials() const override { return 1; }
	virtual UMaterialInterface* GetMaterial(int32 ElementIndex) const override { return ElementIndex == 0 ? Material : nullptr; }
	virtual void GetUsedMaterials(TArray<UMaterialInterface*>& OutMaterials, bool bGetDebugMaterials = false) const override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> Material;

	TArray<SweepSnipe::ShotTrail::FTrailPoint> Points;
	SweepSnipe::ShotTrail::FParams Params;
	FBox LocalBox = FBox(ForceInit);
	double StartTime = 0.0;
};

/** Holds one trail and removes itself when it has faded. Client-only. */
UCLASS(NotPlaceable, Transient)
class SWEEPSNIPE_API AShotTrailActor : public AActor
{
	GENERATED_BODY()

public:
	AShotTrailActor();

	void Setup(TArray<SweepSnipe::ShotTrail::FTrailPoint> Points, const SweepSnipe::ShotTrail::FParams& Params, UMaterialInterface* Material);

	/** The bullet stopped this far along the trail (cm), short of the path it was set up with. */
	void EndAt(float AlongCm);

private:
	UPROPERTY(VisibleAnywhere, Category = "Trail")
	TObjectPtr<UShotTrailComponent> Trail;
};

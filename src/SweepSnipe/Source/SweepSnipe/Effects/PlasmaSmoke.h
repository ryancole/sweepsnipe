// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "Effects/PlasmaSmokeMath.h"
#include "GameFramework/Actor.h"
#include "PlasmaSmoke.generated.h"

/**
 * Draws puffs of glowing smoke as soft camera-facing sprites. Puffs are only ever added: the scene proxy works out
 * where each one is, and drops the finished ones, for each view as it draws. It doesn't follow what it's attached to,
 * so smoke stays where it was let out.
 */
UCLASS(NotBlueprintable, Transient)
class SWEEPSNIPE_API UPlasmaSmokeComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UPlasmaSmokeComponent();

	/** Seconds on this component's clock, which puffs' birth times are on. */
	float GetClock() const;

	/** Add puffs, positioned relative to this component. */
	void AddPuffs(TConstArrayView<SweepSnipe::PlasmaSmoke::FPuff> NewPuffs);

	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
	virtual int32 GetNumMaterials() const override { return 1; }
	virtual UMaterialInterface* GetMaterial(int32 ElementIndex) const override { return ElementIndex == 0 ? Material : nullptr; }
	virtual void GetUsedMaterials(TArray<UMaterialInterface*>& OutMaterials, bool bGetDebugMaterials = false) const override;

protected:
	virtual void OnRegister() override;
	virtual void SendRenderDynamicData_Concurrent() override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> Material;

	TArray<SweepSnipe::PlasmaSmoke::FPuff> Puffs;
	double StartTime = 0.0;
};

/** Holds an explosion's cloud and removes itself when the last puff is gone. Client-only. */
UCLASS(NotPlaceable, Transient)
class SWEEPSNIPE_API APlasmaSmokeActor : public AActor
{
	GENERATED_BODY()

public:
	APlasmaSmokeActor();

	void Setup(TConstArrayView<SweepSnipe::PlasmaSmoke::FPuff> Puffs);

private:
	UPROPERTY(VisibleAnywhere, Category = "Smoke")
	TObjectPtr<UPlasmaSmokeComponent> Smoke;
};

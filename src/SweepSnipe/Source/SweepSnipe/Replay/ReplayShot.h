// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "ReplayShot.generated.h"

struct FRecordedShot;

/** Flat colored triangles, and lines that are as thick on screen from anywhere. The proxy fades them, so nothing ticks. */
UCLASS(NotBlueprintable, Transient)
class SWEEPSNIPE_API UReplayShotComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	struct FCorner
	{
		FVector3f Position = FVector3f::ZeroVector;
		FColor Color = FColor::White;
	};
	struct FLine
	{
		FVector3f From = FVector3f::ZeroVector;
		FVector3f To = FVector3f::ZeroVector;
		FColor Color = FColor::White;
		float Pixels = 2.f;
	};

	UReplayShotComponent();

	/** Three corners to a triangle. All relative to the component. */
	void Setup(TArray<FCorner> InTriangles, TArray<FLine> InLines, UMaterialInterface* InMaterial, float InSeconds);

	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
	virtual int32 GetNumMaterials() const override { return 1; }
	virtual UMaterialInterface* GetMaterial(int32 ElementIndex) const override { return ElementIndex == 0 ? Material : nullptr; }
	virtual void GetUsedMaterials(TArray<UMaterialInterface*>& OutMaterials, bool bGetDebugMaterials = false) const override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> Material;

	TArray<FCorner> Triangles;
	TArray<FLine> Lines;
	FBox LocalBox = FBox(ForceInit);
	double StartTime = 0.0;
	float Seconds = 1.f;
};

/**
 * Shows why a shot in a replay hit or missed: the area it swept, its path, and a ghost of everyone where the shooter saw them,
 * with what it reached in red. Players themselves are drawn where the server had them, which is a little later.
 */
UCLASS(NotPlaceable, Transient)
class SWEEPSNIPE_API AReplayShotActor : public AActor
{
	GENERATED_BODY()

public:
	AReplayShotActor();

	static void Draw(UWorld& World, const FRecordedShot& Shot);

	/** In the replay's time. */
	static constexpr float ShownSeconds = 3.f;

private:
	UPROPERTY(VisibleAnywhere, Category = "Shot")
	TObjectPtr<UReplayShotComponent> Shape;
};

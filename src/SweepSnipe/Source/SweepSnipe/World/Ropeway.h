// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Ropeway.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

/**
 * Cable cars going round a closed rope for ever. They stop shots, so they cut lines of sight as they pass. Where they are
 * follows from the server's clock alone, so nothing replicates and every machine has them in the same place. Players
 * can't ride them: keep the rope out of reach.
 */
UCLASS()
class SWEEPSNIPE_API ARopeway : public AActor
{
	GENERATED_BODY()

public:
	ARopeway();

	virtual void Tick(float DeltaSeconds) override;

	/** Where a car is, that many cm along the rope (any number: it goes round). It hangs level and faces along the rope. */
	FTransform GetCarTransform(double Distance) const;

	double GetLength() const { return Distances.IsEmpty() ? 0.0 : Distances.Last(); }

	/** The cars' path, relative to the actor. The last point joins the first. */
	UPROPERTY(EditAnywhere, Category = "Ropeway")
	TArray<FVector> Path;

	UPROPERTY(EditAnywhere, Category = "Ropeway")
	TObjectPtr<UStaticMesh> CarMesh;

	/** Evenly spaced. */
	UPROPERTY(EditAnywhere, Category = "Ropeway", meta = (ClampMin = "0"))
	int32 NumCars = 8;

	UPROPERTY(EditAnywhere, Category = "Ropeway", meta = (Units = "cm/s"))
	float Speed = 250.f;

	/** Works out the distances along Path. Call it after changing Path in play. */
	void MeasurePath();

protected:
	virtual void BeginPlay() override;

private:
	void PlaceCars();

	/** How far along the rope each point is, and at the end the first again. */
	TArray<double> Distances;

	/** The server's clock, without the small jumps when a client corrects it. */
	double Clock = -1.0;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Cars;
};

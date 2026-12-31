// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SurgeVent.generated.h"

class ACharacter;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * A grating that throws whoever walks onto it to a fixed place, on an arc. The throw is part of the predicted movement
 * (USweepSnipeMovementComponent): client and server both work it out from where the player stands, so it causes no
 * corrections. The actor itself only replicates so that everyone else hears it.
 */
UCLASS()
class SWEEPSNIPE_API ASurgeVent : public AActor
{
	GENERATED_BODY()

public:
	ASurgeVent();

	/** The velocity (cm/s) that takes something from one point to another, rising Rise cm above the higher of them. Gravity is positive. */
	static FVector ThrowVelocity(const FVector& From, const FVector& To, double Rise, double Gravity);

	/** The vent someone with their feet here stands on, if any. */
	static ASurgeVent* FindAt(const UWorld& World, const FVector& Feet);

	FVector GetTarget() const { return GetActorTransform().TransformPosition(Target); }

	/** The velocity it gives someone with their feet here. */
	FVector GetThrow(const FVector& Feet, double Gravity) const { return ThrowVelocity(Feet, GetTarget(), Rise, Gravity); }

	/** Someone was just thrown: called on the server, and at once on the machine of whoever it was. */
	void NotifyThrown(const ACharacter& Who);

	/** Where the feet land, relative to the vent. */
	UPROPERTY(EditAnywhere, Category = "Vent", meta = (MakeEditWidget = true))
	FVector Target = FVector(1000.0, 0.0, 0.0);

	/** How far the arc rises above the vent or the target, whichever is higher. */
	UPROPERTY(EditAnywhere, Category = "Vent", meta = (ClampMin = "1", Units = "cm"))
	float Rise = 400.f;

	/** How near its middle the feet have to be. */
	UPROPERTY(EditAnywhere, Category = "Vent", meta = (ClampMin = "1", Units = "cm"))
	float Radius = 110.f;

	/** Where to walk off the place it throws people to, and where that ends, relative to the vent: for bots, which don't look for drops. Both zero if they can walk away. */
	UPROPERTY(EditAnywhere, Category = "Vent")
	FVector DropFrom = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Vent")
	FVector DropTo = FVector::ZeroVector;

	/** The spray over it, which stops nothing. */
	UPROPERTY(EditAnywhere, Category = "Vent")
	TObjectPtr<UStaticMesh> JetMesh;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_Thrown(const ACharacter* Who);

	void PlayThrow() const;

	UPROPERTY(VisibleAnywhere, Category = "Vent")
	TObjectPtr<UStaticMeshComponent> Jet;
};

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShellCasing.generated.h"

class UCapsuleComponent;
class UPhysicalMaterial;
class UStaticMeshComponent;

/**
 * The spent casing a shot leaves behind: thrown out of the rifle's ejection port, it tumbles, bounces and lies there for
 * a while. Purely cosmetic: each client spawns and simulates its own, so it isn't replicated and never exists on a
 * dedicated server. It only touches the world, so it never gets in the way of players, bullets or grenades.
 */
UCLASS(NotPlaceable, Transient)
class SWEEPSNIPE_API AShellCasing : public AActor
{
	GENERATED_BODY()

public:
	AShellCasing();

	/** Middle of the ejection port on RifleMesh, in the mesh's space (see scripts/blender/create_rifle.py). */
	static const FVector EjectionPort;

	/**
	 * Throw a casing out of a rifle. Port is the ejection port with the rifle's axes (+X toward the muzzle, +Y out of the
	 * port). Eye is the shooter's: a port that's through a wall from there drops its casing on the near side.
	 */
	static void Eject(UWorld* World, const FTransform& Port, const FVector& Eye, const FVector& ShooterVelocity);

private:
	/** Clink. */
	UFUNCTION()
	void OnHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit);

	UPROPERTY(VisibleAnywhere, Category = "Casing")
	TObjectPtr<UCapsuleComponent> Capsule;

	UPROPERTY(VisibleAnywhere, Category = "Casing")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "Casing")
	TObjectPtr<UPhysicalMaterial> Material;

	double LastClinkTime = -1.0;
};

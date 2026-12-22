// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Corpse.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
struct FDeathBlow;

/**
 * The ragdoll a dead player or dummy leaves behind. Purely cosmetic: each client spawns and simulates its own, so it
 * isn't replicated, never exists on a dedicated server, and doesn't block players or bullets. Being its own actor, it
 * outlives the pawn when that respawns.
 */
UCLASS(NotPlaceable, Transient)
class SWEEPSNIPE_API ACorpse : public AActor
{
	GENERATED_BODY()

public:
	ACorpse();

	/**
	 * Leave a ragdoll in Body's current pose, moving at Velocity and pushed by the killing hit. Rifle (optional) is
	 * dropped from where it is. Does nothing on a dedicated server. The caller hides the originals.
	 */
	static void Spawn(const USkeletalMeshComponent& Body, const UStaticMeshComponent* Rifle, const FVector& Velocity, const FDeathBlow& Blow);

private:
	void CopyPose(const USkeletalMeshComponent& Source);
	void Push(const FVector& Velocity, const FDeathBlow& Blow);
	void DropRifle(const UStaticMeshComponent& Source, const FVector& Velocity);

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<USkeletalMeshComponent> Mesh;

	/** Physics shape of the dropped rifle: the rifle mesh has no simple collision of its own. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UBoxComponent> RifleBox;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RifleMesh;
};

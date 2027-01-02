// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Combat/BallisticsMath.h"
#include "GameFramework/Actor.h"
#include "Corpse.generated.h"

class UBoxComponent;
class UCapsuleComponent;
class UPhysicalMaterial;
class UPhysicsControlComponent;
class UStaticMeshComponent;
struct FDeathBlow;

/**
 * The ragdoll a dead player or dummy leaves behind. Purely cosmetic: each client spawns and simulates its own, so it
 * isn't replicated and never exists on a dedicated server. Players and bullets push it, but it never slows or stops them:
 * clients would disagree with the server about where everyone is. Being its own actor, it outlives the pawn when that
 * respawns.
 */
UCLASS(NotPlaceable, Transient)
class SWEEPSNIPE_API ACorpse : public AActor
{
	GENERATED_BODY()

public:
	ACorpse();

	/** Lets the muscles go. Only ticks until they have. */
	virtual void Tick(float DeltaSeconds) override;

	/** Falls on past the Kill Z, for the death camera to watch, and goes once it's far below. */
	virtual void FellOutOfWorld(const UDamageType& DamageType) override;

	/**
	 * Leave a ragdoll in Body's current pose, moving at Velocity and pushed by the killing hit, with a cry. Rifle
	 * (optional) is dropped from where it is. Returns null without one: always on a dedicated server. The caller hides the originals.
	 */
	static ACorpse* Spawn(const USkeletalMeshComponent& Body, const UStaticMeshComponent* Rifle, const FVector& Velocity, const FDeathBlow& Blow);

	/** Keep on the ragdoll something the body wore, where it was on the same bone. */
	void Wear(const UStaticMeshComponent& Worn);

	/**
	 * Let a character shove corpses and dropped rifles aside as it moves. Pusher is a second, physics-only capsule
	 * attached to the character's own one, which itself ignores them so they can't get in the way of its movement.
	 */
	static void ConfigurePusher(UCapsuleComponent& Capsule, UCapsuleComponent& Pusher);

	/** The middle of the body as it lies now, without the rifle. */
	FVector GetCenter() const;

	/** Whether the muscles still hold anything. */
	bool IsTense() const { return TensionSeconds > 0.f; }

	/** Knock whatever corpses and dropped rifles a bullet flies through on this path. The bullet carries on. */
	static void PushAlongPath(UWorld* World, TConstArrayView<FVector> Path);

	/** Throw corpses and dropped rifles within Radius away from an explosion. */
	static void PushFromBlast(UWorld* World, const FVector& Center, float Radius);

	/** Knock away the dropped rifles a melee blow that hit nobody reaches. */
	static void PushRiflesFromMelee(UWorld* World, const SweepSnipe::Ballistics::FAimSample& View);

private:
	/** Thud. */
	UFUNCTION()
	void OnHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit);

	void CopyPose(const USkeletalMeshComponent& Source);
	void Push(const FVector& Velocity, const FDeathBlow& Blow);

	/** The body part a killing bullet hit. */
	FBodyInstance* FindShotBody(const FDeathBlow& Blow) const;

	/** Have the muscles fold the body round the hit for a moment, from the pose Source died in. */
	void Tense(const USkeletalMeshComponent& Source, const FDeathBlow& Blow);

	void DropRifle(const UStaticMeshComponent& Source, const FVector& Velocity);

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<USkeletalMeshComponent> Mesh;

	/** The muscles: pull each joint towards the pose they want (Tense). */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UPhysicsControlComponent> Muscles;

	/** Physics shape of the dropped rifle: the rifle mesh has no simple collision of its own. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UBoxComponent> RifleBox;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RifleMesh;

	/** Grippy, so something kicked by a running player doesn't slide for metres. */
	UPROPERTY()
	TObjectPtr<UPhysicalMaterial> Material;

	/** When a body part last began touching the world, and when it was last seen touching it. */
	struct FContact
	{
		double Start = -1.0;
		double Last = -1.0;
		bool bThudded = false;
	};
	TMap<FName, FContact> Contacts;

	/** How long the muscles take to let go; 0 once they have. */
	float TensionSeconds = 0.f;

	double LastThudTime = -1.0;
	int32 LastThudIndex = INDEX_NONE;
};

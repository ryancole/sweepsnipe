// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "Player/ReloadAnimation.h"
#include "BodyMeshComponent.generated.h"

class UStaticMeshComponent;

/**
 * The body other players see, which can reload the rifle in its hands on top of whatever it's playing (standing, running,
 * crouched, falling): the rifle moves from where the animation holds it, and the arms reach for what the hands hold. It
 * works on the finished pose, so the damage sections follow, on the server as on every client.
 */
UCLASS(ClassGroup = (SweepSnipe))
class SWEEPSNIPE_API UBodyMeshComponent : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	/** The rifle, already attached to InRifleHandBone where the animations hold it. */
	void SetRifle(UStaticMeshComponent* InRifle, FName InRifleHandBone);

	/** Shown from the next time the pose updates. */
	void SetReload(const SweepSnipe::ReloadAnimation::FPose& InReload);
	void ClearReload();

	/** How much of the first-person rifle's movement this one makes: that is exaggerated to show the pieces to the player. */
	UPROPERTY(EditAnywhere, Category = "Reload", meta = (ClampMin = "0"))
	float RifleMovement = 0.5f;

protected:
	virtual void FinalizeBoneTransform() override;

private:
	void PoseReload(TArray<FTransform>& Pose);

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Rifle;

	FName RifleHandBone;
	FTransform RifleInHand = FTransform::Identity;

	SweepSnipe::ReloadAnimation::FPose Reload;
	bool bReloading = false;
};

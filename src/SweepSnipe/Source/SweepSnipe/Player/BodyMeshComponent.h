// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "Player/ReloadAnimation.h"
#include "BodyMeshComponent.generated.h"

class UStaticMeshComponent;

/**
 * The body other players see, with a rifle in its hands. On top of whatever it's playing, it can:
 * - stoop under a height, so a crouched player is no taller moving than still;
 * - hold the rifle at the shoulder as in the standing stance, for animations made with empty hands (the crouched ones);
 * - reload it: the rifle moves from where it's held, and the arms reach for what the hands hold.
 * It works on the finished pose, so the damage sections follow, on the server as on every client.
 */
UCLASS(ClassGroup = (SweepSnipe))
class SWEEPSNIPE_API UBodyMeshComponent : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	/**
	 * The rifle, already attached to InRifleHandBone where the animations hold it, and the animation whose first frame is
	 * the standing stance. Call once the mesh is set and before anything plays on it.
	 */
	void SetRifle(UStaticMeshComponent* InRifle, FName InRifleHandBone, UAnimationAsset* InStance);

	/** The body sinks at the knees to stay under this (cm above its feet). 0 for no limit. */
	void SetMaxHeight(float InMaxHeight) { MaxHeight = InMaxHeight; }

	/** Sinks just as far as another body, whose head may be the only one shown. */
	void SetLeader(const UBodyMeshComponent* InLeader) { Leader = InLeader; }

	/** 0 leaves the rifle and arms to the animation, 1 holds them as in the stance. Shown from the next time the pose updates. */
	void SetHoldWeight(float InHoldWeight) { HoldWeight = InHoldWeight; }

	/** Shown from the next time the pose updates. */
	void SetReload(const SweepSnipe::ReloadAnimation::FPose& InReload);
	void ClearReload() { bReloading = false; }

	/** How much of the first-person rifle's movement this one makes: that is exaggerated to show the pieces to the player. */
	UPROPERTY(EditAnywhere, Category = "Reload", meta = (ClampMin = "0"))
	float RifleMovement = 0.5f;

protected:
	virtual void FinalizeBoneTransform() override;

private:
	void Lower(TArray<FTransform>& Pose);
	void PoseRifle(TArray<FTransform>& Pose);

	float MaxHeight = 0.f;
	float LoweredBy = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<const UBodyMeshComponent> Leader;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Rifle;

	FName RifleHandBone;
	FTransform RifleInHand = FTransform::Identity;

	/** The standing stance, in component space. */
	TArray<FTransform> Stance;
	float HoldWeight = 0.f;

	SweepSnipe::ReloadAnimation::FPose Reload;
	bool bReloading = false;

	/** The rifle isn't where RifleInHand puts it. */
	bool bRifleMoved = false;
};

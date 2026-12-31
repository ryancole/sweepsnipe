// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "Player/ReloadAnimation.h"
#include "ViewArmComponent.generated.h"

/**
 * The owner's arms on the first-person rifle: the character's own mesh, frozen in the stance others see and placed so its
 * hands hold the rifle just where they do in third person. The view holds the rifle further forward than the body does,
 * which would leave the shoulders in sight, so each arm hangs from its hand and is swung down out of the bottom of the
 * view. The rest of the body is collapsed (hiding bones can't do that: the arms hang from the torso). SetHands moves the
 * hands off the rifle. Attach it to the first-person rifle, so it follows it.
 */
UCLASS(ClassGroup = (SweepSnipe))
class SWEEPSNIPE_API UViewArmComponent : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	using FHand = SweepSnipe::ReloadAnimation::FHand;

	UViewArmComponent(const FObjectInitializer& ObjectInitializer);

	/** Takes the first frame of Stance. InRifleInHand is the rifle's transform relative to InRifleHandBone in third person. */
	void Setup(USkeletalMesh* InMesh, UAnimationAsset* Stance, FName InRifleHandBone, const FTransform& InRifleInHand);

	/**
	 * Moves the hands (rifle space). InElbowLag moves both elbows, bending the arms at the wrists and elbows. Costs nothing
	 * while everything stays where the stance has it.
	 */
	void SetHands(const FHand& Left, const FHand& Right, const FVector& InElbowLag);

	/** Whether the left hand wraps around the rifle's handguard (see ForeEndGrip.h), rather than being where the stance has it. */
	void SetForeEndGrip(bool bInForeEndGrip);

	/** Which way the left forearm runs from the hand to the elbow in the stance (rifle space: X toward the muzzle, Y right, Z up). */
	UPROPERTY(EditAnywhere, Category = "First Person")
	FVector LeftForearmDirection = FVector(-0.6f, -0.65f, -0.5f);

	/** Which way the left upper arm runs from the elbow to the shoulder (rifle space). */
	UPROPERTY(EditAnywhere, Category = "First Person")
	FVector LeftUpperArmDirection = FVector(-0.8f, -0.2f, -0.55f);

	UPROPERTY(EditAnywhere, Category = "First Person")
	FVector RightForearmDirection = FVector(-0.75f, 0.3f, -0.6f);

	UPROPERTY(EditAnywhere, Category = "First Person")
	FVector RightUpperArmDirection = FVector(-0.8f, 0.1f, -0.6f);

protected:
	virtual void FinalizeBoneTransform() override;

private:
	void PoseArms(TArray<FTransform>& Pose);
	void RefreshPose();

	FName RifleHandBone;
	FTransform RifleInHand = FTransform::Identity;

	/** Where the rifle is in the stance, in this component's space. */
	FTransform RifleInMesh = FTransform::Identity;

	FHand LeftHand;
	FHand RightHand;
	FVector ElbowLag = FVector::ZeroVector;
	bool bForeEndGrip = true;
	bool bReady = false;
};

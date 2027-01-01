// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Player/AirTransition.h"
#include "Player/TurnInPlace.h"
#include "BodyAnimationComponent.generated.h"

class USkeletalMeshComponent;
class UAnimationAsset;
class UBlendSpace;

/**
 * Animates character bodies from C++ without an Animation Blueprint: each mesh runs a single-node animation instance
 * playing an idle pose, a 2D movement blend space or the falling loop, standing or crouched, chosen from the owner's
 * velocity and crouch state. Crouching or standing up while still plays a transition once.
 * Turning on the spot, the legs follow in steps (see TurnInPlace.h), on bodies that can show it (UBodyMeshComponent).
 * Leaving the ground and landing, the body eases from one to the other (AirTransition.h), on those bodies too.
 * Every mesh added gets the same pose, so the owner's own body matches what others see; the server animates too, so
 * damage sections that follow the bones get lower when crouched.
 */
UCLASS(ClassGroup = (SweepSnipe))
class SWEEPSNIPE_API UBodyAnimationComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBodyAnimationComponent();

	void AddMesh(USkeletalMeshComponent* Mesh);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;

private:
	enum class EState : uint8
	{
		None,
		Idle,
		Move,
		Fall,
		CrouchIdle,
		CrouchMove,
		CrouchEnter,
		CrouchExit,
	};

	void Play(EState NewState);
	UAnimationAsset* AssetFor(EState InState) const;
	void SetBlendPosition(float Direction, float Speed);
	void UpdateTurn(float DeltaTime, bool bStanding);

	UPROPERTY(Transient)
	TArray<TObjectPtr<USkeletalMeshComponent>> Meshes;

	UPROPERTY(Transient)
	TObjectPtr<UAnimationAsset> IdleAnimation;

	UPROPERTY(Transient)
	TObjectPtr<UBlendSpace> MoveBlendSpace;

	UPROPERTY(Transient)
	TObjectPtr<UAnimationAsset> FallAnimation;

	UPROPERTY(Transient)
	TObjectPtr<UAnimationAsset> CrouchIdleAnimation;

	UPROPERTY(Transient)
	TObjectPtr<UBlendSpace> CrouchMoveBlendSpace;

	UPROPERTY(Transient)
	TObjectPtr<UAnimationAsset> CrouchEnterAnimation;

	UPROPERTY(Transient)
	TObjectPtr<UAnimationAsset> CrouchExitAnimation;

	SweepSnipe::TurnInPlace::FTurn Turn;
	SweepSnipe::AirTransition::FTransition AirTransition;
	EState State = EState::None;
	bool bWasCrouched = false;

	/** Time left in a crouch enter or exit transition. */
	float TransitionTimeLeft = 0.f;
};

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BodyAnimationComponent.generated.h"

class USkeletalMeshComponent;
class UAnimationAsset;
class UBlendSpace;

/**
 * Animates character bodies from C++ without an Animation Blueprint: each mesh runs a single-node animation instance
 * playing the idle pose, a 2D movement blend space, or the falling loop, chosen from the owner's velocity.
 * Every mesh added gets the same pose, so the owner's own body matches what others see.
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
	};

	void Play(EState NewState);

	UPROPERTY(Transient)
	TArray<TObjectPtr<USkeletalMeshComponent>> Meshes;

	UPROPERTY(Transient)
	TObjectPtr<UAnimationAsset> IdleAnimation;

	UPROPERTY(Transient)
	TObjectPtr<UBlendSpace> MoveBlendSpace;

	UPROPERTY(Transient)
	TObjectPtr<UAnimationAsset> FallAnimation;

	EState State = EState::None;
};

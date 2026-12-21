// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/BodyAnimationComponent.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/BlendSpace.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Settings/SweepSnipeSettings.h"

namespace
{
	/** Below this horizontal speed (cm/s) the body stands still. */
	constexpr float MoveThreshold = 10.f;
}

UBodyAnimationComponent::UBodyAnimationComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UBodyAnimationComponent::BeginPlay()
{
	Super::BeginPlay();
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	IdleAnimation = Cast<UAnimationAsset>(Settings.IdleAnimation.TryLoad());
	MoveBlendSpace = Cast<UBlendSpace>(Settings.MoveBlendSpace.TryLoad());
	FallAnimation = Cast<UAnimationAsset>(Settings.FallAnimation.TryLoad());
}

void UBodyAnimationComponent::AddMesh(USkeletalMeshComponent* Mesh)
{
	if (Mesh)
	{
		Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Meshes.AddUnique(Mesh);
		State = EState::None;
	}
}

void UBodyAnimationComponent::Play(EState NewState)
{
	if (NewState == State)
	{
		return;
	}
	State = NewState;

	UAnimationAsset* Asset = nullptr;
	switch (NewState)
	{
	case EState::Idle: Asset = IdleAnimation; break;
	case EState::Move: Asset = MoveBlendSpace ? static_cast<UAnimationAsset*>(MoveBlendSpace) : IdleAnimation.Get(); break;
	case EState::Fall: Asset = FallAnimation ? FallAnimation.Get() : IdleAnimation.Get(); break;
	default: break;
	}

	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		if (Mesh && Asset)
		{
			Mesh->PlayAnimation(Asset, /*bLooping*/ true);
		}
	}
}

void UBodyAnimationComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Character)
	{
		return;
	}

	const FVector Velocity = Character->GetVelocity();
	const FVector Horizontal(Velocity.X, Velocity.Y, 0.f);
	const float Speed = Horizontal.Size();
	const bool bFalling = Character->GetCharacterMovement() && Character->GetCharacterMovement()->IsFalling();

	if (bFalling)
	{
		Play(EState::Fall);
	}
	else if (Speed > MoveThreshold && MoveBlendSpace)
	{
		Play(EState::Move);
		const FVector Local = Character->GetActorRotation().UnrotateVector(Horizontal);
		const float Direction = FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X));
		for (USkeletalMeshComponent* Mesh : Meshes)
		{
			if (UAnimSingleNodeInstance* Instance = Mesh ? Mesh->GetSingleNodeInstance() : nullptr)
			{
				Instance->SetBlendSpacePosition(FVector(Direction, Speed, 0.f));
			}
		}
	}
	else
	{
		Play(EState::Idle);
	}
}

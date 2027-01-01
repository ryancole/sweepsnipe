// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/BodyAnimationComponent.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/BlendSpace.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/BodyMeshComponent.h"
#include "Settings/SweepSnipeSettings.h"

namespace
{
	/** Below this horizontal speed (cm/s) the body stands still. */
	constexpr float MoveThreshold = 10.f;

	float PlayLength(const UAnimationAsset* Asset)
	{
		const UAnimSequenceBase* Sequence = Cast<UAnimSequenceBase>(Asset);
		return Sequence ? Sequence->GetPlayLength() : 0.f;
	}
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
	CrouchIdleAnimation = Cast<UAnimationAsset>(Settings.CrouchIdleAnimation.TryLoad());
	CrouchMoveBlendSpace = Cast<UBlendSpace>(Settings.CrouchMoveBlendSpace.TryLoad());
	CrouchEnterAnimation = Cast<UAnimationAsset>(Settings.CrouchEnterAnimation.TryLoad());
	CrouchExitAnimation = Cast<UAnimationAsset>(Settings.CrouchExitAnimation.TryLoad());
}

void UBodyAnimationComponent::AddMesh(USkeletalMeshComponent* Mesh)
{
	if (Mesh)
	{
		Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Meshes.AddUnique(Mesh);
		Mesh->AddTickPrerequisiteComponent(this); // Or its pose may be a frame behind the steps of a turn.
		State = EState::None;
	}
}

UAnimationAsset* UBodyAnimationComponent::AssetFor(EState InState) const
{
	UAnimationAsset* CrouchIdle = CrouchIdleAnimation ? CrouchIdleAnimation.Get() : IdleAnimation.Get();
	switch (InState)
	{
	case EState::Idle: return IdleAnimation;
	case EState::Move: return MoveBlendSpace ? static_cast<UAnimationAsset*>(MoveBlendSpace) : IdleAnimation.Get();
	case EState::Fall: return FallAnimation ? FallAnimation.Get() : IdleAnimation.Get();
	case EState::CrouchIdle: return CrouchIdle;
	case EState::CrouchMove: return CrouchMoveBlendSpace ? static_cast<UAnimationAsset*>(CrouchMoveBlendSpace) : CrouchIdle;
	case EState::CrouchEnter: return CrouchEnterAnimation;
	case EState::CrouchExit: return CrouchExitAnimation;
	default: return nullptr;
	}
}

void UBodyAnimationComponent::Play(EState NewState)
{
	if (NewState == State)
	{
		return;
	}
	State = NewState;

	UAnimationAsset* Asset = AssetFor(NewState);
	const bool bLooping = NewState != EState::CrouchEnter && NewState != EState::CrouchExit;
	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		if (Mesh && Asset)
		{
			Mesh->PlayAnimation(Asset, bLooping);
		}
	}
}

void UBodyAnimationComponent::SetBlendPosition(float Direction, float Speed)
{
	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		if (UAnimSingleNodeInstance* Instance = Mesh ? Mesh->GetSingleNodeInstance() : nullptr)
		{
			Instance->SetBlendSpacePosition(FVector(Direction, Speed, 0.f));
		}
	}
}

void UBodyAnimationComponent::UpdateTurn(float DeltaTime, bool bStanding)
{
	// The mesh's heading, not the actor's: other players' are smoothed between network updates.
	const UBodyMeshComponent* First = Meshes.Num() > 0 ? Cast<UBodyMeshComponent>(Meshes[0]) : nullptr;
	if (!First)
	{
		return;
	}
	Turn.Update(DeltaTime, First->GetHeading(), bStanding);
	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		if (UBodyMeshComponent* Body = Cast<UBodyMeshComponent>(Mesh))
		{
			Body->SetTurn(Turn);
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
	const bool bMoving = Speed > MoveThreshold;
	const bool bFalling = Character->GetCharacterMovement() && Character->GetCharacterMovement()->IsFalling();
	const bool bCrouched = Character->bIsCrouched;

	UpdateTurn(DeltaTime, !bMoving && !bFalling);
	AirTransition.Update(DeltaTime, bFalling, bCrouched, float(Velocity.Z));
	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		if (UBodyMeshComponent* Body = Cast<UBodyMeshComponent>(Mesh))
		{
			Body->SetAirTransition(AirTransition.GetPose());
		}
	}

	// Crouching or standing up while still: play the transition once, unless there's nothing to play.
	if (bCrouched != bWasCrouched)
	{
		bWasCrouched = bCrouched;
		const EState Transition = bCrouched ? EState::CrouchEnter : EState::CrouchExit;
		TransitionTimeLeft = (!bMoving && !bFalling && State != EState::None) ? PlayLength(AssetFor(Transition)) : 0.f;
		if (TransitionTimeLeft > 0.f)
		{
			Play(Transition);
		}
	}
	if (TransitionTimeLeft > 0.f)
	{
		TransitionTimeLeft -= DeltaTime;
		if (!bMoving && !bFalling && TransitionTimeLeft > 0.f)
		{
			return;
		}
		TransitionTimeLeft = 0.f;
	}

	if (bFalling)
	{
		Play(EState::Fall);
	}
	else if (bMoving && (bCrouched ? CrouchMoveBlendSpace : MoveBlendSpace))
	{
		Play(bCrouched ? EState::CrouchMove : EState::Move);
		const FVector Local = Character->GetActorRotation().UnrotateVector(Horizontal);
		SetBlendPosition(FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X)), Speed);
	}
	else
	{
		Play(bCrouched ? EState::CrouchIdle : EState::Idle);
	}
}

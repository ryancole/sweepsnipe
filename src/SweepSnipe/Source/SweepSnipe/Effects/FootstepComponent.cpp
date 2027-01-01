// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/FootstepComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Effects/ShotAudio.h"
#include "Effects/Surface.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/BodyMeshComponent.h"
#include "Player/LocalPlayer.h"
#include "Settings/SweepSnipeSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogFootstep, Log, All);

namespace
{
	/**
	 * Height of the foot bone (the ankle) above the ground: a foot has been picked up above the first and is down again
	 * below the second. It rests at 7 to 10 and swings through 19 to 40, less when crouched; the heel alone lifting
	 * doesn't come back below the second.
	 */
	constexpr float LiftedHeightCm = 17.f;
	constexpr float PlantedHeightCm = 12.5f;

	/** Drops slower than this (cm/s) make no landing sound: small steps down, and settling after a spawn. */
	constexpr float MinLandingSpeed = 200.f;

	/** Stopping drops both feet almost together: steps closer than this are one. Running steps are 0.2 s apart or more. */
	constexpr double MinStepInterval = 0.12;

	/** Below this speed (cm/s) a foot is only being put down after stopping, which is softer. */
	constexpr float StoppedSpeed = 50.f;
	constexpr float StoppedVolume = 0.5f;

	/** How far the ground under a foot may be above or below that under the middle of the body: on a slope, or at the edge of a step. */
	constexpr double GroundReachCm = 45.0;

	/** How much louder a landing is than a running step. */
	constexpr float LandingVolume = 1.5f;
}

UFootstepComponent::UFootstepComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics; // After the body's pose for this frame.
}

void UFootstepComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer)
	{
		SetComponentTickEnabled(false);
	}
}

void UFootstepComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	const UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	const USkeletalMeshComponent* Body = Character ? Character->GetMesh() : nullptr;
	if (!Movement || !Body)
	{
		return;
	}
	if (!Movement->IsMovingOnGround())
	{
		// In the air, or dead. The feet start over on landing, which has its own sound.
		FallSpeed = Movement->IsFalling() ? FMath::Max(-Character->GetVelocity().Z, 0.f) : 0.f;
		for (FFoot& Foot : Feet)
		{
			Foot.bLifted = false;
		}
		return;
	}

	const FVector Ground = Body->GetComponentLocation();
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	float Volume = Character->bIsCrouched ? Settings.FootstepCrouchVolume : 1.f;
	if (FallSpeed >= MinLandingSpeed)
	{
		PlayStep(Ground, Ground.Z, Volume * LandingVolume);
		FallSpeed = 0.f;
		return;
	}
	FallSpeed = 0.f;
	if (Character->GetVelocity().Size2D() < StoppedSpeed)
	{
		Volume *= StoppedVolume;
	}

	const UBodyMeshComponent* Turning = Cast<UBodyMeshComponent>(Body);
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Feet); ++Index)
	{
		FFoot& Foot = Feet[Index];
		const FVector Location = Body->GetSocketLocation(Foot.Bone);
		// Turning on the spot is silent: looking around mustn't give a player away.
		const float Height = Location.Z - Ground.Z - (Turning ? Turning->GetTurnLift(Index) : 0.f);
		if (Height > LiftedHeightCm)
		{
			Foot.bLifted = true;
		}
		else if (Foot.bLifted && Height < PlantedHeightCm)
		{
			Foot.bLifted = false;
			PlayStep(Location, Ground.Z, Volume);
		}
	}
}

void UFootstepComponent::PlayStep(const FVector& Foot, double GroundZ, float Volume)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastStepTime < MinStepInterval)
	{
		return;
	}
	LastStepTime = Now;
	const ESurface Surface = SweepSnipe::FindSurface(*GetWorld(), FVector(Foot.X, Foot.Y, GroundZ), FVector::UpVector, GroundReachCm);
	const TConstArrayView<FSoftObjectPath> Sounds = SweepSnipe::GetFootsteps(Surface);
	if (Sounds.IsEmpty())
	{
		return;
	}
	FVector Location = Foot;
	const bool bOwn = SweepSnipe::IsFirstPerson(GetOwner());
	if (bOwn)
	{
		Volume *= Settings.FootstepOwnVolume;
	}
	else if (const APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		// From the height of their eyes: walls muffle sounds, and low cover that someone looks over mustn't hide their steps.
		Location.Z = Pawn->GetPawnViewLocation().Z;
	}
	const int32 Index = SoundIndex++ % Sounds.Num();
	UE_LOG(LogFootstep, Verbose, TEXT("%s step %d on %s at volume %.2f, %.2f s"), *GetNameSafe(GetOwner()), Index + 1, *UEnum::GetValueAsString(Surface), Volume, Now);
	ShotAudio::PlayAt(GetWorld(), Sounds[Index], Location, Volume, FMath::FRandRange(0.95f, 1.05f), bOwn);
}

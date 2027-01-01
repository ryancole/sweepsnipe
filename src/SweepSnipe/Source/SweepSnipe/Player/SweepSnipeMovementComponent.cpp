// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/SweepSnipeMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Game/SweepSnipeGameState.h"
#include "Player/SweepSnipeCharacter.h"
#include "Settings/SweepSnipeSettings.h"
#include "Weapons/MeleeComponent.h"
#include "World/SurgeVent.h"

namespace
{
	/** Up to full speed at once (cm/s^2). */
	constexpr float LungeAcceleration = 100000.f;

	/** How far a lunge on the ground slides on, at most (cm). At a run it would be into or past the target. */
	constexpr float LungeSlideCm = 25.f;
}

/** A move, and whether it was part of a lunge. */
class FSavedMove_SweepSnipe : public FSavedMove_Character
{
public:
	using Super = FSavedMove_Character;

	virtual void Clear() override
	{
		Super::Clear();
		bLunging = false;
		bWasLunging = false;
	}

	virtual void SetMoveFor(ACharacter* Character, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData) override
	{
		Super::SetMoveFor(Character, InDeltaTime, NewAccel, ClientData);
		if (const USweepSnipeMovementComponent* Movement = Cast<USweepSnipeMovementComponent>(Character->GetCharacterMovement()))
		{
			bLunging = Movement->bLunging;
			bWasLunging = Movement->bWasLunging;
		}
	}

	virtual void PrepMoveFor(ACharacter* Character) override
	{
		Super::PrepMoveFor(Character);
		if (USweepSnipeMovementComponent* Movement = Cast<USweepSnipeMovementComponent>(Character->GetCharacterMovement()))
		{
			Movement->bWasLunging = bWasLunging;
		}
	}

	virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* Character, float MaxDelta) const override
	{
		const FSavedMove_SweepSnipe& Other = static_cast<const FSavedMove_SweepSnipe&>(*NewMove);
		return bLunging == Other.bLunging && bWasLunging == Other.bWasLunging && Super::CanCombineWith(NewMove, Character, MaxDelta);
	}

	virtual uint8 GetCompressedFlags() const override
	{
		return Super::GetCompressedFlags() | (bLunging ? FLAG_Custom_0 : 0);
	}

private:
	bool bLunging = false;
	bool bWasLunging = false;
};

namespace
{
	class FPredictionData final : public FNetworkPredictionData_Client_Character
	{
	public:
		using FNetworkPredictionData_Client_Character::FNetworkPredictionData_Client_Character;

		virtual FSavedMovePtr AllocateNewMove() override { return FSavedMovePtr(new FSavedMove_SweepSnipe()); }
	};
}

void USweepSnipeMovementComponent::BeginPlay()
{
	Super::BeginPlay();
	Melee = GetOwner()->FindComponentByClass<UMeleeComponent>();
}

FNetworkPredictionData_Client* USweepSnipeMovementComponent::GetPredictionData_Client() const
{
	if (!ClientPredictionData)
	{
		const_cast<USweepSnipeMovementComponent*>(this)->ClientPredictionData = new FPredictionData(*this);
	}
	return ClientPredictionData;
}

void USweepSnipeMovementComponent::Crouch(bool bClientSimulation)
{
	IsFalling() ? ChangeCrouchInAir(true, bClientSimulation) : Super::Crouch(bClientSimulation);
}

void USweepSnipeMovementComponent::UnCrouch(bool bClientSimulation)
{
	IsFalling() ? ChangeCrouchInAir(false, bClientSimulation) : Super::UnCrouch(bClientSimulation);
}

void USweepSnipeMovementComponent::ChangeCrouchInAir(bool bCrouch, bool bClientSimulation)
{
	ASweepSnipeCharacter* Character = Cast<ASweepSnipeCharacter>(CharacterOwner);
	if (!Character || !HasValidData())
	{
		bCrouch ? Super::Crouch(bClientSimulation) : Super::UnCrouch(bClientSimulation);
		return;
	}
	const UCapsuleComponent& Capsule = *Character->GetCapsuleComponent();
	const double EyeBefore = Character->GetPawnViewLocation().Z;
	const double FeetBefore = GetActorFeetLocation().Z;
	const float HalfHeightBefore = Capsule.GetScaledCapsuleHalfHeight();

	// The engine shrinks the capsule about its middle, which the eye is nearer to when crouched: it moves by the difference,
	// so that the eye, and with it the head, doesn't.
	const ACharacter* Default = GetDefault<ACharacter>(Character->GetClass());
	const FVector Shift(0.0, 0.0, Default->BaseEyeHeight - Default->CrouchedEyeHeight);
	auto Move = [this](const FVector& By, bool bSweep)
	{
		UpdatedComponent->MoveComponent(By, UpdatedComponent->GetComponentQuat(), bSweep, nullptr, MOVECOMP_NoFlags, ETeleportType::TeleportPhysics);
	};

	if (bClientSimulation)
	{
		// Someone else's player: the new place comes from the server.
		bCrouch ? Super::Crouch(true) : Super::UnCrouch(true);
		const double Shrunk = HalfHeightBefore - Capsule.GetScaledCapsuleHalfHeight();
		if (FMath::IsNearlyZero(Shrunk))
		{
			return;
		}
		const double Rise = Shrunk + (bCrouch ? Shift.Z : -Shift.Z);
		FNetworkPredictionData_Client_Character* ClientData = GetPredictionData_Client_Character();
		if (ClientData && Character->GetLocalRole() == ROLE_SimulatedProxy)
		{
			// Not smoothed, or the head would dip: neither what the engine just put in, which is for feet that stay, nor the shift.
			ClientData->MeshTranslationOffset.Z += Rise;
			ClientData->OriginalMeshTranslationOffset = ClientData->MeshTranslationOffset;
		}
		Character->KeepHeadInAir(Character->GetPawnViewLocation().Z, Rise);
		return;
	}

	if (bCrouch)
	{
		Super::Crouch(false);
		if (Character->bIsCrouched)
		{
			Move(Shift, true);
		}
	}
	else
	{
		// Down first, to grow back into the space it had.
		const FVector Before = UpdatedComponent->GetComponentLocation();
		Move(-Shift, true);
		Super::UnCrouch(false);
		if (Character->bIsCrouched)
		{
			Move(Before - UpdatedComponent->GetComponentLocation(), false); // No room to stand.
			return;
		}
	}
	// Near the ground there may be no room for the legs below: then the head does rise, smoothly.
	Character->KeepHeadInAir(EyeBefore, GetActorFeetLocation().Z - FeetBefore);
}

bool USweepSnipeMovementComponent::HasInertia() const
{
	const ASweepSnipeGameState* State = GetWorld()->GetGameState<ASweepSnipeGameState>();
	return !State || !State->IsStockMovement();
}

float USweepSnipeMovementComponent::GetGroundAcceleration(float Speed) const
{
	// Crouching at a run isn't a slide: it brakes as hard as standing until down to a crouched walk.
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const bool bCrouchedWalk = IsCrouching() && Speed <= MaxWalkSpeedCrouched + 1.f;
	return Settings.WuToCm(bCrouchedWalk ? Settings.CrouchedAccelerationWU : Settings.GroundAccelerationWU);
}

float USweepSnipeMovementComponent::GetStoppingDistance(float Speed) const
{
	return HasInertia() ? FMath::Square(Speed) / (2.f * GetGroundAcceleration(Speed)) : Speed / FMath::Max(GroundFriction * BrakingFrictionFactor, 1.f);
}

void USweepSnipeMovementComponent::CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration)
{
	const double Speed = Velocity.Size();
	// Faster than a run, such as landing from a vent's throw, the engine's friction takes the excess, or it'd be a long slide.
	if (!IsMovingOnGround() || bLunging || Speed > MaxWalkSpeed + 1.f || bHasRequestedVelocity || HasAnimRootMotion() || !HasValidData()
		|| DeltaTime < MIN_TICK_TIME || CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy || !HasInertia())
	{
		Super::CalcVelocity(DeltaTime, Friction, bFluid, BrakingDeceleration);
		return;
	}
	const FVector Wanted = Acceleration.GetSafeNormal() * GetMaxSpeed() * AnalogInputModifier;
	Velocity += (Wanted - Velocity).GetClampedToMaxSize(GetGroundAcceleration(Speed) * DeltaTime);
}

float USweepSnipeMovementComponent::GetMaxSpeed() const
{
	return bLunging ? USweepSnipeSettings::Get().MeleeLungeSpeed : Super::GetMaxSpeed();
}

float USweepSnipeMovementComponent::GetMaxAcceleration() const
{
	return bLunging ? LungeAcceleration : Super::GetMaxAcceleration();
}

FVector USweepSnipeMovementComponent::GetAirControl(float DeltaTime, float TickAirControl, const FVector& FallAcceleration)
{
	return bLunging ? FallAcceleration : Super::GetAirControl(DeltaTime, TickAirControl, FallAcceleration);
}

FVector USweepSnipeMovementComponent::ConsumeInputVector()
{
	const FVector Input = Super::ConsumeInputVector();
	if (!CharacterOwner || !CharacterOwner->IsLocallyControlled())
	{
		return Input; // The lunge comes with the client's moves.
	}
	const FVector Lunge = Melee ? Melee->UpdateLunge() : FVector::ZeroVector;
	bLunging = !Lunge.IsZero();
	return bLunging ? Lunge : Input;
}

void USweepSnipeMovementComponent::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);
	bLunging = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
	if (bLunging && CharacterOwner && CharacterOwner->HasAuthority())
	{
		bLunging = Melee && Melee->AllowLunge();
	}
}

bool USweepSnipeMovementComponent::ClientUpdatePositionAfterServerUpdate()
{
	// Replaying old moves sets their flags; this frame's own move is still to come.
	const bool bLungingNow = bLunging;
	const bool bResult = Super::ClientUpdatePositionAfterServerUpdate();
	bLunging = bLungingNow;
	return bResult;
}

void USweepSnipeMovementComponent::UpdateCharacterStateBeforeMovement(float DeltaSeconds)
{
	Super::UpdateCharacterStateBeforeMovement(DeltaSeconds);
	if (bWasLunging && !bLunging)
	{
		// No flying on past the target, or using a lunge to get about.
		float Fastest = MaxWalkSpeed;
		if (IsMovingOnGround() && HasInertia())
		{
			Fastest = FMath::Min(Fastest, FMath::Sqrt(2.f * GetGroundAcceleration(MaxWalkSpeed) * LungeSlideCm));
		}
		const FVector Horizontal = FVector(Velocity.X, Velocity.Y, 0.0).GetClampedToMaxSize(Fastest);
		Velocity = FVector(Horizontal.X, Horizontal.Y, Velocity.Z);
	}
	bWasLunging = bLunging;

	// Not in a lunge, which would end the throw's speed when it ends. The vent has them once it's over.
	if (!bLunging && IsMovingOnGround() && CharacterOwner->GetLocalRole() != ROLE_SimulatedProxy)
	{
		const FVector Feet = GetActorFeetLocation();
		if (ASurgeVent* Vent = ASurgeVent::FindAt(*GetWorld(), Feet))
		{
			Velocity = Vent->GetThrow(Feet, -GetGravityZ());
			SetMovementMode(MOVE_Falling);
			if (!CharacterOwner->bClientUpdating) // Replaying old moves after a correction isn't another throw.
			{
				Vent->NotifyThrown(*CharacterOwner);
			}
		}
	}
}

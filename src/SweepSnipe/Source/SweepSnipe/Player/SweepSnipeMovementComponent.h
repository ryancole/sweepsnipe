// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "SweepSnipeMovementComponent.generated.h"

class UMeleeComponent;

/**
 * Walking with inertia: on the ground, velocity heads for the one asked for at a fixed acceleration, be it to start, stop
 * or turn round (etc/design/movement.md). Plus the lunge of a melee attack. While lunging the player's own movement keys are replaced by a rush in the
 * direction the melee component gives. It's part of the predicted movement: the client sends one flag with each move, the
 * direction travels as the move's acceleration, and the server runs the same moves, so a lunge causes no corrections.
 * Crouching in the air pulls the feet up and leaves the head where it is.
 * Walking onto a surge vent (ASurgeVent) throws the player, also as part of the predicted movement.
 */
UCLASS()
class SWEEPSNIPE_API USweepSnipeMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	bool IsLunging() const { return bLunging; }

	/** How far someone on the ground slides from this speed (cm/s) once they let go of the keys, in cm. */
	float GetStoppingDistance(float Speed) const;

	virtual void CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration) override;

	virtual void Crouch(bool bClientSimulation = false) override;
	virtual void UnCrouch(bool bClientSimulation = false) override;
	virtual float GetMaxSpeed() const override;
	virtual float GetMaxAcceleration() const override;
	virtual FVector GetAirControl(float DeltaTime, float TickAirControl, const FVector& FallAcceleration) override;
	virtual FVector ConsumeInputVector() override;
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	virtual void UpdateCharacterStateBeforeMovement(float DeltaSeconds) override;
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;

protected:
	virtual void BeginPlay() override;
	virtual bool ClientUpdatePositionAfterServerUpdate() override;

private:
	friend class FSavedMove_SweepSnipe;

	/** False only while comparing with the engine's own movement (ss.StockMovement). */
	bool HasInertia() const;

	/** On the ground at this speed (cm/s^2). */
	float GetGroundAcceleration(float Speed) const;

	void ChangeCrouchInAir(bool bCrouch, bool bClientSimulation);

	UPROPERTY(Transient)
	TObjectPtr<UMeleeComponent> Melee;

	bool bLunging = false;
	/** In the move before: the speed goes when the lunge ends. */
	bool bWasLunging = false;
};

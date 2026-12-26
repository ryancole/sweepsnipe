// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "SweepSnipeDummy.generated.h"

class UCapsuleComponent;
class UDamageSectionsComponent;
class UVitalsComponent;
class UBodyAnimationComponent;
class UFootstepComponent;

/**
 * A practice target with the same body, damage sections and shield/health rules as a player. Can strafe back and forth
 * to practise sweeping. Respawns where it started after dying.
 */
UCLASS()
class SWEEPSNIPE_API ASweepSnipeDummy : public ACharacter
{
	GENERATED_BODY()

public:
	ASweepSnipeDummy(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	void HandleDeadChanged();
	void HandleDeath(AController* Killer);
	void Respawn();

	/** Shoves corpses and dropped rifles aside. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UCapsuleComponent> CorpsePusher;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UDamageSectionsComponent> DamageSections;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UVitalsComponent> Vitals;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UBodyAnimationComponent> BodyAnimation;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UFootstepComponent> Footsteps;

	/** Strafe left and right along the dummy's right vector. */
	UPROPERTY(EditAnywhere, Category = "Dummy")
	bool bStrafe = false;

	/** Distance either side of the start point (cm). */
	UPROPERTY(EditAnywhere, Category = "Dummy", meta = (EditCondition = "bStrafe", ClampMin = "0", Units = "cm"))
	float StrafeDistance = 400.f;

	/** Strafe speed (cm/s); clamped by the movement component's walk speed. */
	UPROPERTY(EditAnywhere, Category = "Dummy", meta = (EditCondition = "bStrafe", ClampMin = "0", Units = "cm/s"))
	float StrafeSpeed = 450.f;

	/** Hold crouch, for practising low targets. */
	UPROPERTY(EditAnywhere, Category = "Dummy")
	bool bCrouched = false;

	FTransform SpawnTransform;
	float StrafeDirection = 1.f;
};

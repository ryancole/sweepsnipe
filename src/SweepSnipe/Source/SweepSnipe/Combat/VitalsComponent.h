// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/Vitals.h"
#include "VitalsComponent.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FOnVitalsDeath, AController* /*Killer*/);

/**
 * Shield over hidden health, run on the server. Only the shield (and whether you're dead) replicates: health is never
 * shown to anyone.
 */
UCLASS(ClassGroup = (SweepSnipe), meta = (BlueprintSpawnableComponent))
class SWEEPSNIPE_API UVitalsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UVitalsComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server: apply a damage-section hit. */
	SweepSnipe::FHitOutcome ApplyHit(EDamageSection Section, float DamageScale, AController* Instigator);

	/** Server: back to full shield and health. */
	void ResetVitals();

	float GetShield() const { return Shield; }
	float GetShieldFraction() const;
	bool IsDead() const { return bDead; }

	/** Server only: health is not replicated. */
	float GetHealthServer() const { return State.Health; }

	/** Without a shield, damage goes straight to health and bullets pass through (useful for range targets). */
	UPROPERTY(EditAnywhere, Category = "Vitals")
	bool bHasShield = true;

	FOnVitalsDeath OnDeath;
	FSimpleMulticastDelegate OnDeadChanged;

protected:
	virtual void BeginPlay() override;

private:
	SweepSnipe::FVitalsParams GetParams() const;
	void PushReplicated();

	UFUNCTION()
	void OnRep_Dead();

	SweepSnipe::FVitals State;

	UPROPERTY(Replicated)
	float Shield = 0.f;

	UPROPERTY(ReplicatedUsing = OnRep_Dead)
	bool bDead = false;
};

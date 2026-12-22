// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GrenadePickup.generated.h"

class ASweepSnipeCharacter;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * A sticky grenade lying on the map. A player with room for one takes it by walking over it; it comes back after a
 * while, and at the start of each round of a duel. The server decides who takes it.
 */
UCLASS()
class SWEEPSNIPE_API AGrenadePickup : public AActor
{
	GENERATED_BODY()

public:
	AGrenadePickup();

	/** Server: put every taken pickup back, such as for a new round. */
	static void RestoreAll(UWorld& World);

	bool IsAvailable() const { return bAvailable; }

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;

private:
	bool IsInReach(const ASweepSnipeCharacter& Player) const;
	void SetAvailable(bool bInAvailable);

	UFUNCTION()
	void OnRep_Available();

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Core;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Band;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UPointLightComponent> Glow;

	/** Time before it comes back after being taken. Negative uses GrenadePickupRespawnSeconds from the game settings. */
	UPROPERTY(EditAnywhere, Category = "Pickup", meta = (Units = "s"))
	float RespawnSeconds = -1.f;

	UPROPERTY(ReplicatedUsing = OnRep_Available)
	bool bAvailable = true;

	/** Server: world time when a taken one comes back. */
	double RestoreTime = 0.0;
};

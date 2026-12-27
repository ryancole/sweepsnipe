// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ItemPickup.generated.h"

class ASweepSnipeCharacter;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * Something lying on the map that a player with room for it takes by walking over it. It comes back after a while, and at
 * the start of each duel. The server decides who takes it.
 */
UCLASS(Abstract)
class SWEEPSNIPE_API AItemPickup : public AActor
{
	GENERATED_BODY()

public:
	AItemPickup();

	/** Server: put every taken pickup back, such as for a new match, and remove those players dropped. */
	static void RestoreAll(UWorld& World);

	bool IsAvailable() const { return bAvailable; }
	/** Server: whether this player has room for it. */
	virtual bool CanTake(const ASweepSnipeCharacter& Player) const PURE_VIRTUAL(AItemPickup::CanTake, return false;);

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;

	/** Server: give it to them. */
	virtual void Take(ASweepSnipeCharacter& Player) PURE_VIRTUAL(AItemPickup::Take, );
	virtual FSoftObjectPath GetMeshAsset() const PURE_VIRTUAL(AItemPickup::GetMeshAsset, return FSoftObjectPath(););
	/** Before it comes back, unless RespawnSeconds says otherwise. */
	virtual float GetDefaultRespawnSeconds() const { return 30.f; }
	/** Dropped by a player: gone for good once taken. */
	virtual bool IsDropped() const { return false; }

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UPointLightComponent> Glow;

private:
	bool IsInReach(const ASweepSnipeCharacter& Player) const;
	void SetAvailable(bool bInAvailable);

	UFUNCTION()
	void OnRep_Available();

	/** Time before it comes back after being taken. Negative uses the game settings. */
	UPROPERTY(EditAnywhere, Category = "Pickup", meta = (Units = "s"))
	float RespawnSeconds = -1.f;

	UPROPERTY(ReplicatedUsing = OnRep_Available)
	bool bAvailable = true;

	/** Server: world time when a taken one comes back. */
	double RestoreTime = 0.0;
};

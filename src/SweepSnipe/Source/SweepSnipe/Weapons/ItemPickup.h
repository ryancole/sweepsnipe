// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ItemPickup.generated.h"

class ASweepSnipeCharacter;
class UPhysicalMaterial;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * Something lying on the map that a player with room for it takes by walking over it. It comes back after a while, and at
 * the start of each duel. The server decides who takes it.
 *
 * It's a physics body, which shots, explosions and melee knock about (Combat/Knock). The server simulates it and clients
 * follow. Only the world stops it: players walk through it and bullets fly through it. Knocked away and left alone, it
 * goes back to its place.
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

	/** Whether a line passes through it, and where. Never while it's taken. */
	bool IsOnLine(const FVector& From, const FVector& To, FVector& OutAt) const;
	FVector GetMiddle() const;
	/** Server: knocked at a point by a shot, an explosion or a blow (kg cm/s). */
	void Push(const FVector& Impulse, const FVector& At);

	virtual void OnRep_ReplicatedMovement() override;
	virtual void FellOutOfWorld(const UDamageType& DamageType) override;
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
	virtual float GetMassKg() const PURE_VIRTUAL(AItemPickup::GetMassKg, return 1.f;);
	/** Dropped by a player: gone for good once taken. */
	virtual bool IsDropped() const { return false; }

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UPointLightComponent> Glow;

	/** The light's height over it, whichever way up it lies. */
	float GlowLiftCm = 0.f;

private:
	void StartPhysics();
	void PlaceGlow();
	/** Server: back where the map has it, lying still. */
	void ReturnHome();
	bool IsInReach(const ASweepSnipeCharacter& Player) const;
	void SetAvailable(bool bInAvailable);

	UFUNCTION()
	void OnRep_Available();

	/** Time before it comes back after being taken. Negative uses the game settings. */
	UPROPERTY(EditAnywhere, Category = "Pickup", meta = (Units = "s"))
	float RespawnSeconds = -1.f;

	UPROPERTY(ReplicatedUsing = OnRep_Available)
	bool bAvailable = true;

	UPROPERTY()
	TObjectPtr<UPhysicalMaterial> PhysicalMaterial;

	/** Server: world time when a taken one comes back. */
	double RestoreTime = 0.0;

	/** Server: where it belongs, and the world time when it goes back there; negative while it's there. */
	FTransform Home;
	double ReturnTime = -1.0;
};

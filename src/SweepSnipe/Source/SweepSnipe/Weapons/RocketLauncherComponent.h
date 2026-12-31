// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapons/GunComponent.h"
#include "RocketLauncherComponent.generated.h"

/**
 * The rocket launcher: a power weapon found on the map, with one rocket in its breech and one on the tray that feeds it. Nobody spawns with it.
 *
 * The shooter's screen shows the flash, sound and kick at once. The rocket itself comes from the server (see ARocket),
 * launched along the aim the client sent, so it follows a round trip later.
 */
UCLASS(ClassGroup = (SweepSnipe), meta = (BlueprintSpawnableComponent))
class SWEEPSNIPE_API URocketLauncherComponent : public UGunComponent
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual FGunStats GetStats() const override;

	/** Whether the player has one, held or not. Known to everyone: others see it on the back. */
	bool IsCarried() const { return bCarried; }
	int32 GetRockets() const { return MagazineAmmo + ReserveAmmo; }
	/** How many a reload begun now would leave in the launcher. Known to everyone, unlike the reserve: they see it. */
	int32 GetRocketsAfterReload() const;

	/** Server: alive, and without a launcher or with room for more rockets. */
	bool HasRoom() const;
	/** Server: take a launcher with this many rockets. With one already, only the rockets. Returns how many there was no room for. */
	int32 PickUp(int32 Rockets);
	/** In a replay: when they last did. Negative before the first. */
	float GetPickedUpTime() const { return PickedUpTime; }
	/** Server: it's gone, with whatever was in it. */
	void Lose();

	/** Server: tell the shooter a rocket hurt someone. */
	void ConfirmHit(bool bKilled);

	/** A rocket leaves, on every machine that shows it. */
	FSimpleMulticastDelegate OnShotShown;

	/** Where a rocket appears to leave the launcher, for one fired from the eye. */
	static FVector GetMuzzleLocation(const FVector& Eye, const FVector& Direction);

protected:
	virtual void FireLocal(int64 TickIndex) override;
	virtual void OnSimTick(const FSweepSnipeSimTick& SimTick) override;

private:
	void ShowShot(const FVector& Origin, const FVector& Direction);

	UFUNCTION(Server, Reliable)
	void Server_Fire(const FShotRequest& Request);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_Fired(FVector_NetQuantize Origin, FVector_NetQuantizeNormal Direction);

	UFUNCTION(Client, Unreliable)
	void Client_HitConfirmed(bool bKilled);

	UFUNCTION(Client, Unreliable)
	void Client_PickedUp();

	UFUNCTION()
	void OnRep_PickedUpTime();

	UPROPERTY(Replicated)
	bool bCarried = false;

	UPROPERTY(Replicated)
	uint8 RocketsAfterReload = 0;

	/** Only replays get this: seconds into the replay when they last took one, or rockets for it. */
	UPROPERTY(ReplicatedUsing = OnRep_PickedUpTime)
	float PickedUpTime = -1.f;
};

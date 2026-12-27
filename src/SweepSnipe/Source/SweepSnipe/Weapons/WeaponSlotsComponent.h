// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WeaponSlotsComponent.generated.h"

class UGunComponent;

UENUM()
enum class EHeldWeapon : uint8
{
	/** Everyone always has one. */
	Rifle,
	/** Only after picking one up. */
	Launcher,
};

/**
 * Which gun is in a player's hands, and changing it. The owner's change starts with the key press; the server checks it
 * and tells everyone else. Changing takes WeaponSwitchSeconds, during which the hands are busy.
 */
UCLASS(ClassGroup = (SweepSnipe), meta = (BlueprintSpawnableComponent))
class SWEEPSNIPE_API UWeaponSlotsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWeaponSlotsComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Owning client: change to the other gun, if there is one and the hands are free. */
	void PressSwitch();
	/** Owning client: change to this one. */
	void Select(EHeldWeapon Weapon);

	EHeldWeapon GetHeld() const { return Held; }
	UGunComponent* GetHeldGun() const { return GetGun(Held); }

	/** Whether the hands are changing guns, as this machine shows it. */
	bool IsSwitching() const;
	/** The same on the server, a little lenient about when it ends, for checking requests. */
	bool IsSwitchingForServer() const;

	/** How far through a change the hands are, 0..1; 1 for none. */
	float GetSwitchFraction() const;
	/** The gun to show: the old one until it's out of sight, then the new one. */
	EHeldWeapon GetShown() const { return GetSwitchFraction() < 0.5f ? Previous : Held; }

	/** Server: change without being asked, such as when the launcher is used up. */
	void ForceSelect(EHeldWeapon Weapon);

	/** The gun an actor holds, or null. */
	static UGunComponent* HeldGunOf(const AActor* Actor);

private:
	UGunComponent* GetGun(EHeldWeapon Weapon) const;
	bool CanSelect(EHeldWeapon Weapon) const;
	/** On this machine: show the change, and put down what the hands were doing with the old gun. */
	void StartSwitch(EHeldWeapon Weapon);

	UFUNCTION(Server, Reliable)
	void Server_Select(EHeldWeapon Weapon);

	/** The server refused: this is what's held. */
	UFUNCTION(Client, Reliable)
	void Client_Correct(EHeldWeapon Weapon);

	UFUNCTION()
	void OnRep_Held(EHeldWeapon Before);

	UPROPERTY(ReplicatedUsing = OnRep_Held)
	EHeldWeapon Held = EHeldWeapon::Rifle;

	EHeldWeapon Previous = EHeldWeapon::Rifle;
	double SwitchStartTime = -1000.0;
};

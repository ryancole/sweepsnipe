// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapons/WeaponSlotsComponent.h"
#include "Combat/VitalsComponent.h"
#include "Effects/ShotAudio.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Player/LocalPlayer.h"
#include "Replay/SweepSnipeReplayController.h"
#include "Settings/SweepSnipeSettings.h"
#include "Weapons/GrenadeComponent.h"
#include "Weapons/MeleeComponent.h"
#include "Weapons/RocketLauncherComponent.h"
#include "Weapons/SniperRifleComponent.h"

namespace
{
	/** Server tolerance on how long a change takes, for network jitter. */
	constexpr double ServerSwitchTolerance = 0.1;
}

UWeaponSlotsComponent::UWeaponSlotsComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UWeaponSlotsComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UWeaponSlotsComponent, Held);
}

UGunComponent* UWeaponSlotsComponent::GetGun(EHeldWeapon Weapon) const
{
	if (Weapon == EHeldWeapon::Launcher)
	{
		return GetOwner()->FindComponentByClass<URocketLauncherComponent>();
	}
	return GetOwner()->FindComponentByClass<USniperRifleComponent>();
}

UGunComponent* UWeaponSlotsComponent::HeldGunOf(const AActor* Actor)
{
	const UWeaponSlotsComponent* Slots = Actor ? Actor->FindComponentByClass<UWeaponSlotsComponent>() : nullptr;
	return Slots ? Slots->GetHeldGun() : nullptr;
}

float UWeaponSlotsComponent::GetSwitchFraction() const
{
	const double Seconds = FMath::Max(USweepSnipeSettings::Get().WeaponSwitchSeconds, 0.01f);
	return float(FMath::Clamp((GetWorld()->GetTimeSeconds() - SwitchStartTime) / Seconds, 0.0, 1.0));
}

bool UWeaponSlotsComponent::IsSwitching() const
{
	return GetSwitchFraction() < 1.f;
}

bool UWeaponSlotsComponent::IsSwitchingForServer() const
{
	return GetWorld()->GetTimeSeconds() - SwitchStartTime < USweepSnipeSettings::Get().WeaponSwitchSeconds - ServerSwitchTolerance;
}

bool UWeaponSlotsComponent::CanSelect(EHeldWeapon Weapon) const
{
	const UVitalsComponent* Vitals = GetOwner()->FindComponentByClass<UVitalsComponent>();
	const URocketLauncherComponent* Launcher = GetOwner()->FindComponentByClass<URocketLauncherComponent>();
	return Weapon != Held && (!Vitals || !Vitals->IsDead()) && (Weapon != EHeldWeapon::Launcher || (Launcher && Launcher->IsCarried()));
}

void UWeaponSlotsComponent::PressSwitch()
{
	Select(Held == EHeldWeapon::Rifle ? EHeldWeapon::Launcher : EHeldWeapon::Rifle);
}

void UWeaponSlotsComponent::Select(EHeldWeapon Weapon)
{
	const UGrenadeComponent* Grenades = GetOwner()->FindComponentByClass<UGrenadeComponent>();
	const UMeleeComponent* Melee = GetOwner()->FindComponentByClass<UMeleeComponent>();
	if (IsSwitching() || !CanSelect(Weapon) || (Grenades && Grenades->IsThrowing()) || (Melee && Melee->IsAttacking()))
	{
		return;
	}
	if (!GetOwner()->HasAuthority()) // Where the owner is the server too, the request below does it.
	{
		StartSwitch(Weapon);
	}
	Server_Select(Weapon);
}

void UWeaponSlotsComponent::Server_Select_Implementation(EHeldWeapon Weapon)
{
	const UGrenadeComponent* Grenades = GetOwner()->FindComponentByClass<UGrenadeComponent>();
	const UMeleeComponent* Melee = GetOwner()->FindComponentByClass<UMeleeComponent>();
	if (IsSwitchingForServer() || !CanSelect(Weapon) || (Grenades && Grenades->IsThrowingForServer()) || (Melee && Melee->IsAttackingForServer()))
	{
		Client_Correct(Held);
		return;
	}
	StartSwitch(Weapon);
}

void UWeaponSlotsComponent::Client_Correct_Implementation(EHeldWeapon Weapon)
{
	if (Weapon != Held)
	{
		StartSwitch(Weapon);
	}
}

void UWeaponSlotsComponent::ForceSelect(EHeldWeapon Weapon)
{
	if (Weapon != Held)
	{
		StartSwitch(Weapon);
	}
}

void UWeaponSlotsComponent::OnRep_Held(EHeldWeapon Before)
{
	if (Held != Before) // The owner has usually made the change already.
	{
		const EHeldWeapon Now = Held;
		Held = Before;
		StartSwitch(Now);
	}
}

void UWeaponSlotsComponent::StartSwitch(EHeldWeapon Weapon)
{
	if (UGunComponent* Gun = GetHeldGun())
	{
		const APawn* Pawn = Cast<APawn>(GetOwner());
		if (Pawn && Pawn->IsLocallyControlled())
		{
			Gun->LeaveScope();
		}
		if (Gun->IsReloading())
		{
			Gun->InterruptReload();
		}
	}
	Previous = Held;
	Held = Weapon;
	// A jump in a replay only finds another gun in the hands: they changed some time before.
	SwitchStartTime = ASweepSnipeReplayController::IsJumping(*GetWorld()) ? -1000.0 : GetWorld()->GetTimeSeconds();
	const FSoftObjectPath& Sound = USweepSnipeSettings::Get().WeaponSwitchSound;
	if (SweepSnipe::IsFirstPerson(GetOwner()))
	{
		ShotAudio::Play2D(GetWorld(), Sound);
	}
	else
	{
		ShotAudio::PlayAttached(Sound, GetOwner()->GetRootComponent());
	}
}

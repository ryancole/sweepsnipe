// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapons/RocketLauncherComponent.h"
#include "Combat/SweepSnipeSimSubsystem.h"
#include "Combat/VitalsComponent.h"
#include "Effects/ShotAudio.h"
#include "Effects/ShotEffects.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Player/LocalPlayer.h"
#include "Replay/SweepSnipeReplayController.h"
#include "Settings/SweepSnipeSettings.h"
#include "Weapons/Rocket.h"
#include "Weapons/WeaponSlotsComponent.h"

namespace
{
	/** Muzzle relative to the eye, along the aim: forward, right and down, in cm. The tube rests on the right shoulder. */
	constexpr float MuzzleForwardCm = 75.f;
	constexpr float MuzzleRightCm = 17.f;
	constexpr float MuzzleDownCm = 14.f;

#if !UE_BUILD_SHIPPING
	FAutoConsoleCommandWithWorld GiveLauncherCommand(
		TEXT("ss.GiveLauncher"),
		TEXT("Give every living player a full rocket launcher. Only where the match runs."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (!World || World->GetNetMode() == NM_Client)
			{
				return;
			}
			for (TActorIterator<APawn> It(World); It; ++It)
			{
				URocketLauncherComponent* Launcher = It->FindComponentByClass<URocketLauncherComponent>();
				if (Launcher && Launcher->HasRoom())
				{
					Launcher->PickUp(USweepSnipeSettings::Get().LauncherMagazineSize + USweepSnipeSettings::Get().LauncherMaxReserve);
				}
			}
		}));
#endif
}

void URocketLauncherComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// Others see the rockets in it.
	RESET_REPLIFETIME_CONDITION(URocketLauncherComponent, MagazineAmmo, COND_None);
	DOREPLIFETIME(URocketLauncherComponent, bCarried);
	DOREPLIFETIME_CONDITION(URocketLauncherComponent, RocketsAfterReload, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(URocketLauncherComponent, PickedUpTime, COND_ReplayOnly);
}

FGunStats URocketLauncherComponent::GetStats() const
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	return { Settings.LauncherMagazineSize, Settings.LauncherFireIntervalSeconds, Settings.LauncherReloadSeconds, Settings.LauncherZoomLevels, FSoftObjectPath() }; // Its reload sounds as it moves: see LauncherAnimation::ECue.
}

int32 URocketLauncherComponent::GetRocketsAfterReload() const
{
	return GetOwnerRole() == ROLE_SimulatedProxy ? RocketsAfterReload : FMath::Min(GetRockets(), GetStats().MagazineSize);
}

FVector URocketLauncherComponent::GetMuzzleLocation(const FVector& Eye, const FVector& Direction)
{
	return Eye + FRotationMatrix(Direction.Rotation()).TransformVector(FVector(MuzzleForwardCm, MuzzleRightCm, -MuzzleDownCm));
}

// ---------------------------------------------------------------------------------------------------------------------
// Carrying one

bool URocketLauncherComponent::HasRoom() const
{
	const UVitalsComponent* Vitals = GetOwner()->FindComponentByClass<UVitalsComponent>();
	return (!Vitals || !Vitals->IsDead()) && (!bCarried || ReserveAmmo < USweepSnipeSettings::Get().LauncherMaxReserve);
}

int32 URocketLauncherComponent::PickUp(int32 Rockets)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	if (!bCarried)
	{
		bCarried = true;
		MagazineAmmo = FMath::Clamp(Rockets, 0, Settings.LauncherMagazineSize);
		ReserveAmmo = 0;
		Rockets -= MagazineAmmo;
	}
	const int32 Added = FMath::Clamp(Rockets, 0, FMath::Max(Settings.LauncherMaxReserve - ReserveAmmo, 0));
	ReserveAmmo += Added;
	PickedUpTime = SweepSnipe::Replay::GetRecordingTime(*GetWorld()).Get(-1.f);
	Client_PickedUp();
	return Rockets - Added;
}

void URocketLauncherComponent::OnRep_PickedUpTime()
{
	if (SweepSnipe::IsWatched(GetOwner()) && ASweepSnipeReplayController::IsNow(*GetWorld(), PickedUpTime))
	{
		ShotAudio::Play2D(GetWorld(), USweepSnipeSettings::Get().LauncherPickupSound);
	}
}

void URocketLauncherComponent::Lose()
{
	bCarried = false;
	bReloading = false;
	MagazineAmmo = 0;
	ReserveAmmo = 0;
	ZoomIndex = 0;
}

void URocketLauncherComponent::Client_PickedUp_Implementation()
{
	PlayOwnSound(USweepSnipeSettings::Get().LauncherPickupSound);
}

void URocketLauncherComponent::OnSimTick(const FSweepSnipeSimTick& SimTick)
{
	Super::OnSimTick(SimTick);
	if (GetOwner()->HasAuthority())
	{
		RocketsAfterReload = uint8(GetRocketsAfterReload());
	}

	// Used up, it's thrown away once the kick has settled, and the rifle comes back out.
	if (GetOwner()->HasAuthority() && bCarried && GetRockets() == 0 && !AreHandsBusyForServer()
		&& GetWorld()->GetTimeSeconds() - LastServerFireTime >= GetStats().FireIntervalSeconds)
	{
		if (Slots)
		{
			Slots->ForceSelect(EHeldWeapon::Rifle);
		}
		Lose();
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Firing

void URocketLauncherComponent::FireLocal(int64 TickIndex)
{
	const FShotRequest Request = BeginShot(TickIndex);
	if (SweepSnipe::IsLocalHuman(GetOwner()))
	{
		PlayOwnSound(USweepSnipeSettings::Get().LauncherFireSound);
		ShowShot(Request.CurOrigin, Request.CurDirection);
	}
	Server_Fire(Request);
	KickView(USweepSnipeSettings::Get().LauncherRecoilDegrees);
	OnShotFired.Broadcast();
}

void URocketLauncherComponent::Server_Fire_Implementation(const FShotRequest& Request)
{
	if (!AcceptShot(Request))
	{
		return;
	}
	// Exactly along the aim: no spread. From the eye, so it goes where the reticle is however close that is.
	ARocket::Launch(*GetWorld(), CastChecked<APawn>(GetOwner()), Request.CurOrigin, Request.CurDirection.GetSafeNormal());
	Multicast_Fired(Request.CurOrigin, Request.CurDirection);
}

void URocketLauncherComponent::Multicast_Fired_Implementation(FVector_NetQuantize Origin, FVector_NetQuantizeNormal Direction)
{
	if (!SweepSnipe::IsLocalHuman(GetOwner())) // Whose own shot is already on screen.
	{
		ShotAudio::PlayAt(GetWorld(), USweepSnipeSettings::Get().LauncherFireSound, Origin);
		ShowShot(Origin, Direction);
	}
}

void URocketLauncherComponent::ShowShot(const FVector& Origin, const FVector& Direction)
{
	const FVector Muzzle = GetMuzzleLocation(Origin, Direction);
	ShotEffects::SpawnMuzzleFlash(GetWorld(), Muzzle, Direction);
	ShotEffects::SpawnBackblast(GetWorld(), Muzzle, Direction);
	OnShotShown.Broadcast();
}

void URocketLauncherComponent::ConfirmHit(bool bKilled)
{
	Client_HitConfirmed(bKilled);
}

void URocketLauncherComponent::Client_HitConfirmed_Implementation(bool bKilled)
{
	LastHitConfirmTime = GetWorld()->GetTimeSeconds();
	bLastHitKill = bKilled;
}

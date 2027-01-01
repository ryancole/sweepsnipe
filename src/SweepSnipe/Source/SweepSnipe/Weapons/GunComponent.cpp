// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapons/GunComponent.h"
#include "Combat/SweepSnipeSimSubsystem.h"
#include "Components/AudioComponent.h"
#include "Effects/ShotAudio.h"
#include "Engine/World.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Player/LocalPlayer.h"
#include "Replay/MatchReplay.h"
#include "Settings/SweepSnipeSettings.h"
#include "Weapons/GrenadeComponent.h"
#include "Weapons/MeleeComponent.h"
#include "Weapons/WeaponSlotsComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeGun, Log, All);

namespace
{
	/** A trigger press waits this many ticks for the gun to become ready before it's dropped. */
	constexpr int64 TriggerBufferTicks = 6;
	/** Server tolerance on the fire interval, for network jitter. */
	constexpr double ServerFireIntervalTolerance = 0.1;

	bool IsUnitDirection(const FVector& V)
	{
		return !V.ContainsNaN() && FMath::IsNearlyEqual(V.SizeSquared(), 1.f, 0.01f);
	}
}

UGunComponent::UGunComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UGunComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UGunComponent, MagazineAmmo, COND_ReplayOrOwner);
	DOREPLIFETIME_CONDITION(UGunComponent, ReserveAmmo, COND_ReplayOrOwner);
	DOREPLIFETIME(UGunComponent, bReloading);
	DOREPLIFETIME_CONDITION(UGunComponent, ReloadRecordedTime, COND_ReplayOnly);
	DOREPLIFETIME_CONDITION(UGunComponent, ZoomIndex, COND_SkipOwner);
}

void UGunComponent::BeginPlay()
{
	Super::BeginPlay();
	Grenades = GetOwner()->FindComponentByClass<UGrenadeComponent>();
	Melee = GetOwner()->FindComponentByClass<UMeleeComponent>();
	Slots = GetOwner()->FindComponentByClass<UWeaponSlotsComponent>();

	if (USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>())
	{
		FrameHandle = Sim->OnFrame.AddUObject(this, &UGunComponent::OnFrame);
		TickHandle = Sim->OnSimTick.AddUObject(this, &UGunComponent::OnSimTick);
	}
}

void UGunComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>())
	{
		Sim->OnFrame.Remove(FrameHandle);
		Sim->OnSimTick.Remove(TickHandle);
	}
	Super::EndPlay(EndPlayReason);
}

bool UGunComponent::IsLocallyControlled() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	return Pawn && Pawn->IsLocallyControlled();
}

void UGunComponent::PlayOwnSound(const FSoftObjectPath& Sound) const
{
	if (SweepSnipe::IsFirstPerson(GetOwner()))
	{
		ShotAudio::Play2D(GetWorld(), Sound);
	}
}

bool UGunComponent::IsHeld() const
{
	return !Slots || Slots->GetHeldGun() == this;
}

bool UGunComponent::AreHandsBusy() const
{
	return (Grenades && Grenades->IsThrowing()) || (Melee && Melee->IsAttacking()) || (Slots && Slots->IsSwitching());
}

bool UGunComponent::AreHandsBusyForServer() const
{
	return (Grenades && Grenades->IsThrowingForServer()) || (Melee && Melee->IsAttackingForServer()) || (Slots && Slots->IsSwitchingForServer());
}

float UGunComponent::GetMagnification() const
{
	const TConstArrayView<float> Levels = GetStats().ZoomLevels;
	return ZoomIndex > 0 && Levels.IsValidIndex(ZoomIndex - 1) ? FMath::Max(Levels[ZoomIndex - 1], 1.f) : 1.f;
}

float UGunComponent::GetFieldOfView() const
{
	// Magnification scales the tangent of the half-angle.
	const float BaseHalf = FMath::DegreesToRadians(USweepSnipeSettings::Get().BaseFieldOfView * 0.5f);
	return FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(BaseHalf) / GetMagnification()));
}

// ---------------------------------------------------------------------------------------------------------------------
// Input

void UGunComponent::PressTrigger()
{
	if (USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>())
	{
		// Handled on the next simulation tick.
		TriggerQueuedTick = Sim->GetTickIndex();
	}
}

void UGunComponent::RequestReload()
{
	const FGunStats Stats = GetStats();
	if (!IsHeld() || IsReloading() || AreHandsBusy() || ReserveAmmo <= 0 || MagazineAmmo >= Stats.MagazineSize)
	{
		return;
	}
	bReloadRequested = true;
	ReloadRequestTime = GetWorld()->GetTimeSeconds();
	ZoomIndex = 0;
	Server_Reload();
	if (SweepSnipe::IsLocalHuman(GetOwner()))
	{
		OwnReloadAudio = ShotAudio::Start2D(GetWorld(), Stats.ReloadSound);
	}
	OnReloadStarted.Broadcast();
}

void UGunComponent::InterruptReload()
{
	bReloading = false;
	bReloadRequested = false;
	if (OwnReloadAudio.IsValid())
	{
		OwnReloadAudio->FadeOut(0.05f, 0.f);
	}
	OnReloadInterrupted.Broadcast();
}

void UGunComponent::CycleZoom()
{
	const int32 Levels = GetStats().ZoomLevels.Num();
	if (!IsHeld() || IsReloading() || AreHandsBusy() || Levels == 0)
	{
		return;
	}
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	ZoomIndex = uint8((ZoomIndex + 1) % (Levels + 1));
	Server_SetZoom(ZoomIndex);
	PlayOwnSound(ZoomIndex > 0 ? Settings.ZoomInSound : Settings.ZoomOutSound);
}

void UGunComponent::LeaveScope()
{
	if (ZoomIndex > 0)
	{
		ZoomIndex = 0;
		Server_SetZoom(0);
		PlayOwnSound(USweepSnipeSettings::Get().ZoomOutSound);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Simulation

UGunComponent::FViewSample UGunComponent::CaptureView() const
{
	FViewSample Sample;
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (Pawn && Pawn->GetController())
	{
		Sample.Origin = Pawn->GetPawnViewLocation();
		Sample.Rotation = Pawn->GetController()->GetControlRotation().Quaternion();
		Sample.bValid = true;
	}
	return Sample;
}

void UGunComponent::OnFrame()
{
	if (!IsLocallyControlled())
	{
		return;
	}
	LastFrameView = ThisFrameView;
	ThisFrameView = CaptureView();
	if (!LastFrameView.bValid)
	{
		LastFrameView = ThisFrameView;
	}
}

void UGunComponent::OnSimTick(const FSweepSnipeSimTick& SimTick)
{
	if (GetOwner()->HasAuthority() && bReloading && GetWorld()->GetTimeSeconds() >= ReloadEndTime)
	{
		ServerFinishReload();
	}

	if (!IsLocallyControlled() || !ThisFrameView.bValid)
	{
		return;
	}

	// The view at this tick's moment, between the last two rendered frames.
	PrevTickView = CurTickView;
	CurTickView.Origin = FMath::Lerp(LastFrameView.Origin, ThisFrameView.Origin, SimTick.FrameAlpha);
	CurTickView.Rotation = FQuat::Slerp(LastFrameView.Rotation, ThisFrameView.Rotation, SimTick.FrameAlpha);
	CurTickView.bValid = true;
	if (!PrevTickView.bValid)
	{
		PrevTickView = CurTickView;
	}

	// The server has the reload once it replicates; give up on a request it never took.
	if (bReloadRequested && (bReloading || GetWorld()->GetTimeSeconds() - ReloadRequestTime > 1.0))
	{
		bReloadRequested = false;
	}

	if (TriggerQueuedTick == INDEX_NONE)
	{
		return;
	}
	if (CanFireOnTick(SimTick.Index))
	{
		TriggerQueuedTick = INDEX_NONE;
		FireLocal(SimTick.Index);
	}
	else if (MagazineAmmo <= 0 && IsHeld() && !IsReloading() && !AreHandsBusy())
	{
		TriggerQueuedTick = INDEX_NONE;
		if (ReserveAmmo > 0)
		{
			RequestReload();
		}
		else
		{
			PlayOwnSound(USweepSnipeSettings::Get().DryFireSound);
		}
	}
	else if (SimTick.Index - TriggerQueuedTick > TriggerBufferTicks)
	{
		TriggerQueuedTick = INDEX_NONE;
	}
}

bool UGunComponent::CanFireOnTick(int64 TickIndex) const
{
	return MagazineAmmo > 0 && IsHeld() && !IsReloading() && !AreHandsBusy()
		&& TickIndex - LastFireTick >= USweepSnipeSettings::Get().ToTicks(GetStats().FireIntervalSeconds)
		&& ASweepSnipeGameState::IsCombatAllowed(GetWorld());
}

bool UGunComponent::IsReadyToFire() const
{
	const USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>();
	return Sim && CanFireOnTick(Sim->GetTickIndex() + 1);
}

FShotRequest UGunComponent::BeginShot(int64 TickIndex)
{
	LastFireTick = TickIndex;
	if (!GetOwner()->HasAuthority())
	{
		--MagazineAmmo; // Predicted; the server's value replaces it. Offline or hosting, AcceptShot takes the round.
	}

	FShotRequest Request;
	Request.ShotId = NextShotId++;
	Request.PrevOrigin = PrevTickView.Origin;
	Request.PrevDirection = PrevTickView.Rotation.GetForwardVector();
	Request.CurOrigin = CurTickView.Origin;
	Request.CurDirection = CurTickView.Rotation.GetForwardVector();
	if (const AGameStateBase* GameState = GetWorld()->GetGameState())
	{
		Request.ClientServerTime = GameState->GetServerWorldTimeSeconds();
	}
	return Request;
}

void UGunComponent::KickView(float Degrees)
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (AController* Controller = Pawn ? Pawn->GetController() : nullptr)
	{
		FRotator Rotation = Controller->GetControlRotation();
		Rotation.Pitch += Degrees;
		Controller->SetControlRotation(Rotation);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Server

bool UGunComponent::AcceptShot(const FShotRequest& Request)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const double Now = GetWorld()->GetTimeSeconds();
	const APawn* Pawn = Cast<APawn>(GetOwner());

	auto Reject = [&](const TCHAR* Reason)
	{
		UE_LOG(LogSweepSnipeGun, Warning, TEXT("%s rejected shot %d: %s"), *GetName(), Request.ShotId, Reason);
		return false;
	};

	if (!Pawn || Request.ShotId <= LastServerShotId)
	{
		return Reject(TEXT("stale or duplicate"));
	}
	LastServerShotId = Request.ShotId;
	if (bReloading || MagazineAmmo <= 0)
	{
		return Reject(TEXT("no ammo or reloading"));
	}
	if (!IsHeld())
	{
		return Reject(TEXT("not in the hands"));
	}
	if (AreHandsBusyForServer())
	{
		return Reject(TEXT("throwing a grenade, in a melee or changing weapons"));
	}
	if (!ASweepSnipeGameState::IsCombatAllowed(GetWorld()))
	{
		return Reject(TEXT("firing isn't allowed in this phase of the match"));
	}
	if (Now - LastServerFireTime < GetStats().FireIntervalSeconds - ServerFireIntervalTolerance)
	{
		return Reject(TEXT("faster than the fire interval"));
	}
	if (!IsUnitDirection(Request.PrevDirection) || !IsUnitDirection(Request.CurDirection))
	{
		return Reject(TEXT("bad aim"));
	}
	if (FVector::Dist(FVector(Request.CurOrigin), Pawn->GetPawnViewLocation()) > Settings.MaxViewOriginErrorCm
		|| FVector::Dist(FVector(Request.PrevOrigin), FVector(Request.CurOrigin)) > Settings.MaxViewOriginErrorCm)
	{
		return Reject(TEXT("view origin too far from the server's"));
	}

	LastServerFireTime = Now;
	--MagazineAmmo;
	return true;
}

void UGunComponent::Server_Reload_Implementation()
{
	const FGunStats Stats = GetStats();
	if (!IsHeld() || bReloading || AreHandsBusyForServer() || ReserveAmmo <= 0 || MagazineAmmo >= Stats.MagazineSize)
	{
		return;
	}
	bReloading = true;
	ReloadRecordedTime = SweepSnipe::Replay::GetRecordingTime(*GetWorld()).Get(-1.f);
	ZoomIndex = 0;
	ReloadEndTime = GetWorld()->GetTimeSeconds() + Stats.ReloadSeconds;
	OnRep_Reloading();
}

void UGunComponent::OnRep_Reloading()
{
	if (bReloading && !IsLocallyControlled()) // The owner's began with the key press.
	{
		OnReloadStarted.Broadcast();
	}
}

void UGunComponent::ServerFinishReload()
{
	const int32 Needed = GetStats().MagazineSize - MagazineAmmo;
	const int32 Moved = FMath::Clamp(Needed, 0, ReserveAmmo);
	MagazineAmmo += Moved;
	ReserveAmmo -= Moved;
	bReloading = false;
}

void UGunComponent::Server_SetZoom_Implementation(uint8 InZoomIndex)
{
	if (!bReloading)
	{
		ZoomIndex = uint8(FMath::Min<int32>(InZoomIndex, GetStats().ZoomLevels.Num()));
	}
}

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapons/SniperRifleComponent.h"
#include "Combat/DamageSectionsComponent.h"
#include "Combat/SweepSnipeSimSubsystem.h"
#include "Components/AudioComponent.h"
#include "DrawDebugHelpers.h"
#include "Effects/Corpse.h"
#include "Effects/ShotAudio.h"
#include "Effects/ShotEffects.h"
#include "Game/SweepSnipeGameState.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Player/LocalPlayer.h"
#include "Settings/SweepSnipeSettings.h"
#include "TimerManager.h"
#include "Weapons/GrenadeComponent.h"
#include "Weapons/MeleeComponent.h"

using namespace SweepSnipe::Ballistics;

DEFINE_LOG_CATEGORY_STATIC(LogSniperRifle, Log, All);

namespace
{
	/** A trigger press waits this many ticks for the rifle to become ready before it's dropped. */
	constexpr int64 TriggerBufferTicks = 6;
	/** Server tolerance on the fire interval, for network jitter. */
	constexpr double ServerFireIntervalTolerance = 0.1;

	uint32 SpreadSeed(int32 ShotId)
	{
		return HashCombine(GetTypeHash(ShotId), 0x5EEDu);
	}

	bool IsUnitDirection(const FVector& V)
	{
		return !V.ContainsNaN() && FMath::IsNearlyEqual(V.SizeSquared(), 1.f, 0.01f);
	}
}

USniperRifleComponent::USniperRifleComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void USniperRifleComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(USniperRifleComponent, MagazineAmmo, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(USniperRifleComponent, ReserveAmmo, COND_OwnerOnly);
	DOREPLIFETIME(USniperRifleComponent, bReloading);
	DOREPLIFETIME_CONDITION(USniperRifleComponent, ZoomIndex, COND_SkipOwner);
}

void USniperRifleComponent::BeginPlay()
{
	Super::BeginPlay();
	Grenades = GetOwner()->FindComponentByClass<UGrenadeComponent>();
	Melee = GetOwner()->FindComponentByClass<UMeleeComponent>();

	if (GetOwner()->HasAuthority())
	{
		ResetAmmo();
	}

	if (USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>())
	{
		FrameHandle = Sim->OnFrame.AddUObject(this, &USniperRifleComponent::OnFrame);
		TickHandle = Sim->OnSimTick.AddUObject(this, &USniperRifleComponent::OnSimTick);
	}
}

void USniperRifleComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>())
	{
		Sim->OnFrame.Remove(FrameHandle);
		Sim->OnSimTick.Remove(TickHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void USniperRifleComponent::ResetAmmo()
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	MagazineAmmo = Settings.MagazineSize;
	ReserveAmmo = Settings.MaxReserveAmmo;
	bReloading = false;
	ZoomIndex = 0;
}

bool USniperRifleComponent::IsLocallyControlled() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	return Pawn && Pawn->IsLocallyControlled();
}

void USniperRifleComponent::PlayOwnSound(const FSoftObjectPath& Sound) const
{
	if (SweepSnipe::IsLocalHuman(GetOwner()))
	{
		ShotAudio::Play2D(GetWorld(), Sound);
	}
}

bool USniperRifleComponent::AreHandsBusy() const
{
	return (Grenades && Grenades->IsThrowing()) || (Melee && Melee->IsAttacking());
}

bool USniperRifleComponent::AreHandsBusyForServer() const
{
	return (Grenades && Grenades->IsThrowingForServer()) || (Melee && Melee->IsAttackingForServer());
}

float USniperRifleComponent::GetMagnification() const
{
	const TArray<float>& Levels = USweepSnipeSettings::Get().ZoomLevels;
	return ZoomIndex > 0 && Levels.IsValidIndex(ZoomIndex - 1) ? FMath::Max(Levels[ZoomIndex - 1], 1.f) : 1.f;
}

float USniperRifleComponent::GetFieldOfView() const
{
	// Magnification scales the tangent of the half-angle.
	const float BaseHalf = FMath::DegreesToRadians(USweepSnipeSettings::Get().BaseFieldOfView * 0.5f);
	return FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(BaseHalf) / GetMagnification()));
}

float USniperRifleComponent::SpreadDegrees(bool bScoped) const
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	return bScoped ? Settings.SpreadScopedDegrees : Settings.SpreadUnscopedDegrees;
}

// ---------------------------------------------------------------------------------------------------------------------
// Input

void USniperRifleComponent::PressTrigger()
{
	if (USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>())
	{
		// Handled on the next simulation tick.
		TriggerQueuedTick = Sim->GetTickIndex();
	}
}

void USniperRifleComponent::RequestReload()
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	if (IsReloading() || AreHandsBusy() || ReserveAmmo <= 0 || MagazineAmmo >= Settings.MagazineSize)
	{
		return;
	}
	bReloadRequested = true;
	ReloadRequestTime = GetWorld()->GetTimeSeconds();
	ZoomIndex = 0;
	Server_Reload();
	if (SweepSnipe::IsLocalHuman(GetOwner()))
	{
		OwnReloadAudio = ShotAudio::Start2D(GetWorld(), Settings.ReloadSound);
	}
	OnReloadStarted.Broadcast();
}

void USniperRifleComponent::InterruptReload()
{
	bReloading = false;
	bReloadRequested = false;
	if (OwnReloadAudio.IsValid())
	{
		OwnReloadAudio->FadeOut(0.05f, 0.f);
	}
	OnReloadInterrupted.Broadcast();
}

void USniperRifleComponent::CycleZoom()
{
	if (IsReloading() || AreHandsBusy())
	{
		return;
	}
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const int32 Levels = Settings.ZoomLevels.Num();
	ZoomIndex = uint8((ZoomIndex + 1) % (Levels + 1));
	Server_SetZoom(ZoomIndex);
	PlayOwnSound(ZoomIndex > 0 ? Settings.ZoomInSound : Settings.ZoomOutSound);
}

void USniperRifleComponent::LeaveScope()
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

USniperRifleComponent::FViewSample USniperRifleComponent::CaptureView() const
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

void USniperRifleComponent::OnFrame()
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

void USniperRifleComponent::OnSimTick(const FSweepSnipeSimTick& SimTick)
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
	else if (MagazineAmmo <= 0 && !IsReloading() && !AreHandsBusy())
	{
		TriggerQueuedTick = INDEX_NONE; // Empty: just a click until the player reloads.
		PlayOwnSound(USweepSnipeSettings::Get().DryFireSound);
	}
	else if (SimTick.Index - TriggerQueuedTick > TriggerBufferTicks)
	{
		TriggerQueuedTick = INDEX_NONE;
	}
}

bool USniperRifleComponent::CanFireOnTick(int64 TickIndex) const
{
	return MagazineAmmo > 0 && !IsReloading() && !AreHandsBusy() && TickIndex - LastFireTick >= USweepSnipeSettings::Get().FireIntervalTicks()
		&& ASweepSnipeGameState::IsCombatAllowed(GetWorld());
}

bool USniperRifleComponent::IsReadyToFire() const
{
	const USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>();
	return Sim && CanFireOnTick(Sim->GetTickIndex() + 1);
}

FSweepSurface USniperRifleComponent::BuildSurface(const FShotRequest& Request, bool bScoped) const
{
	FSweepSurface Surface;
	Surface.Prev.Origin = Request.PrevOrigin;
	Surface.Prev.Direction = Request.PrevDirection.GetSafeNormal();
	Surface.Cur.Origin = Request.CurOrigin;
	Surface.Cur.Direction = Request.CurDirection.GetSafeNormal();

	// One spread rotation for both aims: the sweep keeps its shape and is offset as a whole.
	FRandomStream Stream(SpreadSeed(Request.ShotId));
	const FQuat Spread = SpreadRotation(Surface.Cur.Direction, SpreadDegrees(bScoped), Stream);
	Surface.Prev.Direction = Spread.RotateVector(Surface.Prev.Direction);
	Surface.Cur.Direction = Spread.RotateVector(Surface.Cur.Direction);
	Surface.Range = USweepSnipeSettings::Get().HitscanRangeCm();
	return Surface;
}

FSoftObjectPath USniperRifleComponent::NextFireSound()
{
	const TArray<FSoftObjectPath>& Sounds = USweepSnipeSettings::Get().FireSounds;
	return Sounds.IsEmpty() ? FSoftObjectPath() : Sounds[FireSoundIndex++ % Sounds.Num()];
}

void USniperRifleComponent::StartActionCycle()
{
	FTimerHandle Handle;
	GetWorld()->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		PlayOwnSound(USweepSnipeSettings::Get().CycleSound);
		OnActionCycled.Broadcast();
	}), FMath::Max(USweepSnipeSettings::Get().CycleDelaySeconds, 0.01f), false);
}

void USniperRifleComponent::FireLocal(int64 TickIndex)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	LastFireTick = TickIndex;
	if (!GetOwner()->HasAuthority())
	{
		--MagazineAmmo; // Predicted; the server's value replaces it. Offline or hosting, Server_Fire below takes the round.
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

	// Shown at once on the shooter's screen: muzzle flash and tracer. A bot has none; a host sees its shots like any other's.
	if (SweepSnipe::IsLocalHuman(GetOwner()))
	{
		const FSweepSurface Surface = BuildSurface(Request, IsScoped());
		if (USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>())
		{
			Sim->FireCosmeticShot(GetOwner(), Surface, true);
		}
		ShotEffects::SpawnMuzzleFlash(GetWorld(), ShotEffects::MuzzleLocation(Surface.Cur.Origin, Surface.Cur.Direction), Surface.Cur.Direction);
		PlayOwnSound(NextFireSound());
		StartActionCycle();
	}

	Server_Fire(Request);

	// Recoil kicks the view up after the shot.
	if (APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		if (AController* Controller = Pawn->GetController())
		{
			FRotator Rotation = Controller->GetControlRotation();
			Rotation.Pitch += Settings.RecoilDegrees;
			Controller->SetControlRotation(Rotation);
		}
	}

	OnShotFired.Broadcast();
}

// ---------------------------------------------------------------------------------------------------------------------
// Server

void USniperRifleComponent::Server_Fire_Implementation(const FShotRequest& Request)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	APawn* Pawn = Cast<APawn>(GetOwner());

	auto Reject = [&Request](const TCHAR* Reason)
	{
		UE_LOG(LogSniperRifle, Warning, TEXT("Rejected shot %d: %s"), Request.ShotId, Reason);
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
	if (AreHandsBusyForServer())
	{
		return Reject(TEXT("throwing a grenade or in a melee"));
	}
	if (!ASweepSnipeGameState::IsCombatAllowed(World))
	{
		return Reject(TEXT("firing isn't allowed in this phase of the match"));
	}
	if (Now - LastServerFireTime < Settings.FireIntervalSeconds - ServerFireIntervalTolerance)
	{
		return Reject(TEXT("faster than the fire interval"));
	}
	if (!IsUnitDirection(Request.PrevDirection) || !IsUnitDirection(Request.CurDirection))
	{
		return Reject(TEXT("bad aim"));
	}
	const FVector ServerEye = Pawn->GetPawnViewLocation();
	if (FVector::Dist(FVector(Request.CurOrigin), ServerEye) > Settings.MaxViewOriginErrorCm
		|| FVector::Dist(FVector(Request.PrevOrigin), FVector(Request.CurOrigin)) > Settings.MaxViewOriginErrorCm)
	{
		return Reject(TEXT("view origin too far from the server's"));
	}

	LastServerFireTime = Now;
	--MagazineAmmo;

	if (USweepSnipeSimSubsystem* Sim = World->GetSubsystem<USweepSnipeSimSubsystem>())
	{
		Sim->FireAuthoritativeShot(this, Request.ShotId, BuildSurface(Request, IsScoped()), Sim->GetRewindSeconds(*Pawn, Request.ClientServerTime));
	}
}

void USniperRifleComponent::HandleAuthoritativeShotProgress(int32 ShotId, const FShotRecord& Record, const FBulletState& Bullet,
	int32 FirstPathPoint, int32 FirstEvent, TConstArrayView<FSectionCapsule> Capsules)
{
	USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>();

	FShotResult Result;
	Result.ShotId = ShotId;
	Result.bFinished = !Bullet.bAlive;
	for (int32 Index = FirstPathPoint; Index < Record.Path.Num(); ++Index)
	{
		Result.Path.Add(Record.Path[Index]);
	}

	TArray<FVector_NetQuantize> Blood;
	for (int32 Index = FirstEvent; Index < Record.Events.Num(); ++Index)
	{
		const FShotEvent& Event = Record.Events[Index];
		if (Event.Type == EShotEventType::Ricochet || Event.Type == EShotEventType::WorldImpact)
		{
			Result.Ricochets.Add(Event.Location);
			continue;
		}
		if (Event.Type != EShotEventType::SectionHit)
		{
			continue;
		}

		FConfirmedHit& Hit = Result.Hits.AddDefaulted_GetRef();
		const UDamageSectionsComponent* Target = Sim ? Sim->GetTarget(Event.TargetIndex) : nullptr;
		Hit.Target = Target ? Target->GetOwner() : nullptr;
		Hit.Location = Event.Location;
		Hit.Normal = Event.Normal;
		Hit.Section = Event.Section;
		Hit.bKilled = Event.bKilled;
		Hit.bPassedThrough = Event.bPassedThrough;
		Hit.bHitscan = Event.bHitscan;
		if (Capsules.IsValidIndex(Event.CapsuleIndex))
		{
			Hit.SectionA = Capsules[Event.CapsuleIndex].A;
			Hit.SectionB = Capsules[Event.CapsuleIndex].B;
			Hit.SectionRadius = Capsules[Event.CapsuleIndex].Radius;
		}
		Blood.Add(Event.Location);
	}

	if (USweepSnipeSimSubsystem::IsShotDebugEnabled())
	{
		UE_LOG(LogSniperRifle, Log, TEXT("Shot %d: path %s -> %s, %d hit(s), %d impact(s), %s"), ShotId,
			Record.Path.Num() > 0 ? *Record.Path[0].ToCompactString() : TEXT("-"),
			Record.Path.Num() > 0 ? *Record.Path.Last().ToCompactString() : TEXT("-"),
			Result.Hits.Num(), Result.Ricochets.Num(), Bullet.bAlive ? TEXT("flying") : TEXT("finished"));
		for (const FConfirmedHit& Hit : Result.Hits)
		{
			UE_LOG(LogSniperRifle, Log, TEXT("  hit %s section %s at %s%s%s"), *GetNameSafe(Hit.Target),
				*UEnum::GetValueAsString(Hit.Section), *Hit.Location.ToCompactString(),
				Hit.bKilled ? TEXT(" KILLED") : TEXT(""), Hit.bPassedThrough ? TEXT(" (passed through)") : TEXT(""));
		}
	}

	Client_ShotResult(Result);
	if (Blood.Num() > 0)
	{
		Multicast_Blood(Blood);
	}

	// Everyone else draws the shot from the server's hitscan path, then flies the rest cosmetically.
	if (FirstPathPoint == 0 && FirstEvent == 0)
	{
		FShotCosmetic Cosmetic;
		for (const FVector& Point : Record.Path)
		{
			Cosmetic.Path.Add(Point);
		}
		for (const FShotEvent& Event : Record.Events)
		{
			if (Event.Type == EShotEventType::Ricochet || Event.Type == EShotEventType::WorldImpact)
			{
				FShotImpact& Impact = Cosmetic.Impacts.AddDefaulted_GetRef();
				Impact.Location = Event.Location;
				Impact.Normal = Event.Normal;
				Impact.bRicochet = Event.Type == EShotEventType::Ricochet;
			}
		}
		Cosmetic.bContinues = Bullet.bAlive;
		Cosmetic.ContinueDirection = Bullet.Direction;
		Cosmetic.ContinueSpeed = Bullet.Speed;
		Cosmetic.DistanceTravelled = Bullet.DistanceTravelled;
		Multicast_ShotCosmetic(Cosmetic);
	}
}

void USniperRifleComponent::Server_Reload_Implementation()
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	if (bReloading || AreHandsBusyForServer() || ReserveAmmo <= 0 || MagazineAmmo >= Settings.MagazineSize)
	{
		return;
	}
	bReloading = true;
	ZoomIndex = 0;
	ReloadEndTime = GetWorld()->GetTimeSeconds() + Settings.ReloadSeconds;
	OnRep_Reloading();
}

void USniperRifleComponent::OnRep_Reloading()
{
	if (bReloading && !IsLocallyControlled()) // The owner's began with the key press.
	{
		OnReloadStarted.Broadcast();
	}
}

void USniperRifleComponent::ServerFinishReload()
{
	const int32 Needed = USweepSnipeSettings::Get().MagazineSize - MagazineAmmo;
	const int32 Moved = FMath::Clamp(Needed, 0, ReserveAmmo);
	MagazineAmmo += Moved;
	ReserveAmmo -= Moved;
	bReloading = false;
}

void USniperRifleComponent::Server_SetZoom_Implementation(uint8 InZoomIndex)
{
	if (!bReloading)
	{
		ZoomIndex = uint8(FMath::Min<int32>(InZoomIndex, USweepSnipeSettings::Get().ZoomLevels.Num()));
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Clients

void USniperRifleComponent::Client_ShotResult_Implementation(const FShotResult& Result)
{
	UWorld* World = GetWorld();
	for (const FConfirmedHit& Hit : Result.Hits)
	{
		LastHitConfirmTime = World->GetTimeSeconds();
		bLastHitKill = Hit.bKilled;
		bLastHitHeadshot = Hit.Section == EDamageSection::Head;
		OnHitConfirmed.Broadcast(Hit);
	}

	if (USweepSnipeSimSubsystem::IsShotDebugEnabled())
	{
		FShotRecord Record;
		TArray<FSectionCapsule> Capsules;
		for (const FVector_NetQuantize& Point : Result.Path)
		{
			Record.Path.Add(Point);
		}
		for (const FConfirmedHit& Hit : Result.Hits)
		{
			FShotEvent& Event = Record.Events.AddDefaulted_GetRef();
			Event.Type = EShotEventType::SectionHit;
			Event.Location = Hit.Location;
			Event.Normal = Hit.Normal;
			Event.Section = Hit.Section;
			Event.CapsuleIndex = Capsules.Num();
			FSectionCapsule& Capsule = Capsules.AddDefaulted_GetRef();
			Capsule.A = Hit.SectionA;
			Capsule.B = Hit.SectionB;
			Capsule.Radius = Hit.SectionRadius;
			Capsule.Type = Hit.Section;
		}
		for (const FVector_NetQuantize& Point : Result.Ricochets)
		{
			FShotEvent& Event = Record.Events.AddDefaulted_GetRef();
			Event.Type = EShotEventType::WorldImpact;
			Event.Location = Point;
		}
		USweepSnipeSimSubsystem::DebugDrawRecord(World, Record, 0, 0, FColor::Green, Capsules);
	}
}

void USniperRifleComponent::Multicast_ShotCosmetic_Implementation(const FShotCosmetic& Cosmetic)
{
	UWorld* World = GetWorld();
	if (World->GetNetMode() == NM_DedicatedServer || SweepSnipe::IsLocalHuman(GetOwner()) || Cosmetic.Path.Num() == 0)
	{
		return; // The shooter already drew their own.
	}

	const FVector Start = Cosmetic.Path[0];
	const FVector Forward = Cosmetic.Path.Num() > 1 ? (FVector(Cosmetic.Path[1]) - Start).GetSafeNormal() : FVector::ForwardVector;
	ShotEffects::SpawnMuzzleFlash(World, ShotEffects::MuzzleLocation(Start, Forward), Forward);
	TArray<FVector> Path;
	Path.Reserve(Cosmetic.Path.Num());
	for (const FVector_NetQuantize& Point : Cosmetic.Path)
	{
		Path.Add(Point);
	}
	ShotEffects::SpawnTrail(World, Path, true);
	ShotAudio::PlayAt(World, NextFireSound(), Start);
	StartActionCycle();
	ShotAudio::PlayNearMiss(World, Path, GetOwner());
	ACorpse::PushAlongPath(World, Path);
	for (const FShotImpact& Impact : Cosmetic.Impacts)
	{
		ShotEffects::SpawnWorldImpact(World, Impact.Location, Impact.Normal);
		ShotAudio::PlayImpact(World, Impact.Location, Impact.bRicochet);
	}

	if (Cosmetic.bContinues)
	{
		if (USweepSnipeSimSubsystem* Sim = World->GetSubsystem<USweepSnipeSimSubsystem>())
		{
			FBulletState Bullet;
			Bullet.Position = Cosmetic.Path.Last();
			Bullet.Direction = Cosmetic.ContinueDirection;
			Bullet.Speed = Cosmetic.ContinueSpeed;
			Bullet.DistanceTravelled = Cosmetic.DistanceTravelled;
			Bullet.bAlive = true;
			Sim->ContinueCosmeticShot(GetOwner(), Bullet);
		}
	}
}

void USniperRifleComponent::Multicast_Blood_Implementation(const TArray<FVector_NetQuantize>& Locations)
{
	for (const FVector_NetQuantize& Location : Locations)
	{
		ShotEffects::SpawnBlood(GetWorld(), Location, FVector::UpVector);
	}
}

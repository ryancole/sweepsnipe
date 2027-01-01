// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapons/SniperRifleComponent.h"
#include "Combat/DamageSectionsComponent.h"
#include "Combat/SweepSnipeSimSubsystem.h"
#include "DrawDebugHelpers.h"
#include "Effects/Corpse.h"
#include "Effects/ShotAudio.h"
#include "Effects/ShotEffects.h"
#include "Effects/Surface.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Player/LocalPlayer.h"
#include "Replay/SweepSnipeReplayController.h"
#include "Settings/SweepSnipeSettings.h"
#include "TimerManager.h"

using namespace SweepSnipe::Ballistics;

DEFINE_LOG_CATEGORY_STATIC(LogSniperRifle, Log, All);

namespace
{
	uint32 SpreadSeed(int32 ShotId)
	{
		return HashCombine(GetTypeHash(ShotId), 0x5EEDu);
	}
}

FGunStats USniperRifleComponent::GetStats() const
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	return { Settings.MagazineSize, Settings.FireIntervalSeconds, Settings.ReloadSeconds, Settings.ZoomLevels, Settings.ReloadSound };
}

void USniperRifleComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner()->HasAuthority())
	{
		ResetAmmo();
	}
}

void USniperRifleComponent::ResetAmmo()
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	MagazineAmmo = Settings.MagazineSize;
	ReserveAmmo = Settings.MaxReserveAmmo;
	bReloading = false;
	ZoomIndex = 0;
}

float USniperRifleComponent::SpreadDegrees(bool bScoped) const
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	return bScoped ? Settings.SpreadScopedDegrees : Settings.SpreadUnscopedDegrees;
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
	return ShotAudio::NextVariation(USweepSnipeSettings::Get().FireSounds, FireSoundIndex);
}

void USniperRifleComponent::StartActionCycle()
{
	FTimerHandle Handle;
	GetWorld()->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		PlayOwnSound(ShotAudio::NextVariation(USweepSnipeSettings::Get().CycleSounds, CycleSoundIndex));
		OnActionCycled.Broadcast();
	}), FMath::Max(USweepSnipeSettings::Get().CycleDelaySeconds, 0.01f), false);
}

void USniperRifleComponent::FireLocal(int64 TickIndex)
{
	const FShotRequest Request = BeginShot(TickIndex);

	// Shown at once on the shooter's screen: muzzle flash and tracer. A bot has none; a host sees its shots like any other's.
	if (SweepSnipe::IsLocalHuman(GetOwner()))
	{
		const FSweepSurface Surface = BuildSurface(Request, IsScoped());
		if (USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>())
		{
			Sim->FireCosmeticShot(GetOwner(), Surface, true);
		}
		PlayOwnSound(NextFireSound());
		OnShotShown.Broadcast();
		StartActionCycle();
	}

	Server_Fire(Request);

	KickView(USweepSnipeSettings::Get().RecoilDegrees);
	OnShotFired.Broadcast();
}

// ---------------------------------------------------------------------------------------------------------------------
// Server

void USniperRifleComponent::Server_Fire_Implementation(const FShotRequest& Request)
{
	if (!AcceptShot(Request))
	{
		return;
	}
	OnShotAccepted.Broadcast(Request.ShotId);
	if (USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>())
	{
		Sim->FireAuthoritativeShot(this, Request.ShotId, BuildSurface(Request, IsScoped()), Sim->GetRewindSeconds(*CastChecked<APawn>(GetOwner()), Request.ClientServerTime));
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

	if (!Result.Hits.IsEmpty())
	{
		OnShotHit.Broadcast(ShotId);
	}
	Client_ShotResult(Result);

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

void USniperRifleComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(USniperRifleComponent, RecordedShot, COND_ReplayOnly);
}

void USniperRifleComponent::RecordShot(const FSweepSurface& Surface, const FShotRecord& Record, TConstArrayView<FSectionCapsule> Capsules, double RewindSeconds)
{
	const TOptional<float> Time = SweepSnipe::Replay::GetRecordingTime(*GetWorld());
	if (!Time)
	{
		return;
	}
	FRecordedShot Shot;
	Shot.Time = *Time;
	Shot.PrevOrigin = Surface.Prev.Origin;
	Shot.PrevDirection = Surface.Prev.Direction;
	Shot.CurOrigin = Surface.Cur.Origin;
	Shot.CurDirection = Surface.Cur.Direction;
	Shot.RewindSeconds = float(RewindSeconds);
	for (const FVector& Point : Record.Path)
	{
		Shot.Path.Add(Point);
	}
	for (const FSectionCapsule& Capsule : Capsules)
	{
		FRecordedSection& Section = Shot.Sections.AddDefaulted_GetRef();
		Section.A = Capsule.A;
		Section.B = Capsule.B;
		Section.Radius = Capsule.Radius;
	}
	for (const FShotEvent& Event : Record.Events)
	{
		if (Event.Type == EShotEventType::SectionHit)
		{
			Shot.bHit = true;
			Shot.bHeadshot |= Event.Section == EDamageSection::Head;
			Shot.bKilled |= Event.bKilled;
			if (Shot.Sections.IsValidIndex(Event.CapsuleIndex))
			{
				Shot.Sections[Event.CapsuleIndex].bHit = true;
			}
		}
	}
	RecordedShot = MoveTemp(Shot);
}

// ---------------------------------------------------------------------------------------------------------------------
// Clients

void USniperRifleComponent::OnRep_RecordedShot()
{
	ASweepSnipeReplayController::NoteShot(*GetWorld(), Cast<APawn>(GetOwner()), RecordedShot);
}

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
	const FVector End = Cosmetic.Path.Num() > 1 ? FVector(Cosmetic.Path[1]) : Start + FVector::ForwardVector;
	const FVector Muzzle = ShotEffects::MuzzleLocation(GetOwner(), Start, End);
	ShotEffects::SpawnMuzzleFlash(World, Muzzle, (End - Start).GetSafeNormal());
	TArray<FVector> Path;
	Path.Reserve(Cosmetic.Path.Num());
	for (const FVector_NetQuantize& Point : Cosmetic.Path)
	{
		Path.Add(Point);
	}
	ShotEffects::SpawnTrail(World, Path, Muzzle);
	const FSoftObjectPath Report = NextFireSound();
	if (SweepSnipe::IsWatched(GetOwner()))
	{
		PlayOwnSound(Report);
	}
	else
	{
		ShotAudio::PlayAt(World, Report, Start);
	}
	OnShotShown.Broadcast();
	StartActionCycle();
	ShotAudio::PlayNearMiss(World, Path, GetOwner());
	ACorpse::PushAlongPath(World, Path);
	for (const FShotImpact& Impact : Cosmetic.Impacts)
	{
		const ESurface Surface = SweepSnipe::FindSurface(*World, Impact.Location, Impact.Normal);
		ShotEffects::SpawnWorldImpact(World, Impact.Location, Impact.Normal, Surface);
		ShotAudio::PlayImpact(World, Impact.Location, Impact.bRicochet, Surface);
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

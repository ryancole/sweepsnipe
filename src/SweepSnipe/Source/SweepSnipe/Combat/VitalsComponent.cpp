// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/VitalsComponent.h"
#include "Effects/Blood.h"
#include "Effects/ParticleEffects.h"
#include "Effects/ShotAudio.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Player/LocalPlayer.h"
#include "Replay/SweepSnipeReplayController.h"
#include "Settings/SweepSnipeSettings.h"

using namespace SweepSnipe;

UVitalsComponent::UVitalsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

void UVitalsComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UVitalsComponent, Shield);
	DOREPLIFETIME(UVitalsComponent, DeathBlow);
	DOREPLIFETIME(UVitalsComponent, bDead);
}

void UVitalsComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner()->HasAuthority())
	{
		ResetVitals();
	}
	else if (!Cast<APawn>(GetOwner()))
	{
		SetComponentTickEnabled(false); // Clients only tick for a player's own shield cues.
	}
}

FVitalsParams UVitalsComponent::GetParams() const
{
	FVitalsParams Params = FVitalsParams::FromSettings(USweepSnipeSettings::Get());
	if (!bHasShield)
	{
		Params.MaxShield = 0.f;
	}
	return Params;
}

void UVitalsComponent::ResetVitals()
{
	State = FVitals::Full(GetParams());
	Attackers.Reset();
	LastAttacker.Reset();
	PushReplicated();
}

TArray<AController*> UVitalsComponent::GetAttackers() const
{
	TArray<AController*> Result;
	for (const TWeakObjectPtr<AController>& Attacker : Attackers)
	{
		if (Attacker.IsValid())
		{
			Result.Add(Attacker.Get());
		}
	}
	return Result;
}

float UVitalsComponent::GetShieldFraction() const
{
	const float MaxShield = USweepSnipeSettings::Get().MaxShield;
	return MaxShield > 0.f ? FMath::Clamp(Shield / MaxShield, 0.f, 1.f) : 0.f;
}

void UVitalsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetOwner()->HasAuthority())
	{
		if (!State.IsDead())
		{
			const FVitalsParams Params = GetParams();
			State.Regenerate(DeltaTime, Params);
			if (State.Shield >= Params.MaxShield && State.Health >= Params.MaxHealth)
			{
				Attackers.Reset();
				LastAttacker.Reset();
			}
			PushReplicated();
		}
	}
	TickShieldCues(DeltaTime); // Only does anything for the local player, who may also be the server.
}

void UVitalsComponent::TickShieldCues(float DeltaTime)
{
	if (!IsFirstPerson(GetOwner()))
	{
		return;
	}
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const FShieldCues Cues = ShieldCues.Update(GetShieldFraction(), bDead, DeltaTime, Settings.LowShieldWarningFraction, Settings.LowShieldWarningInterval);
	if (Cues.bWarning)
	{
		ShotAudio::Play2D(GetWorld(), Settings.LowShieldWarningSound);
	}
	if (Cues.bRechargeStarted)
	{
		ShotAudio::Play2D(GetWorld(), Settings.ShieldRechargeSound);
	}
}

FHitOutcome UVitalsComponent::ApplyHit(EDamageSection Section, float DamageScale, AController* Instigator, const FVector& Location, const FVector& Direction, bool bNoScope, int32 Part)
{
	check(GetOwner()->HasAuthority());
	const FHitOutcome Outcome = State.ApplyHit(Section, GetParams(), DamageScale);
	FDeathBlow Blow;
	Blow.Location = Location;
	Blow.Direction = Direction;
	Blow.Section = Section;
	Blow.Weapon = EWeaponKind::Rifle;
	Blow.bNoScope = bNoScope;
	Blow.Part = Part >= 0 && Part < FDeathBlow::NoPart ? uint8(Part) : FDeathBlow::NoPart;
	FinishHit(Outcome, Blow, Instigator, Location);
	return Outcome;
}

FHitOutcome UVitalsComponent::ApplyBlast(float Damage, bool bLethal, AController* Instigator, const FVector& Center, const FVector& Direction, EWeaponKind Weapon, bool bStuck)
{
	check(GetOwner()->HasAuthority());
	const FHitOutcome Outcome = bLethal ? State.Kill() : State.ApplyDamage(Damage, GetParams());
	FDeathBlow Blow;
	Blow.Location = Center;
	Blow.Direction = Direction;
	Blow.Section = EDamageSection::Body;
	Blow.Weapon = Weapon;
	Blow.bStuck = bStuck;
	FinishHit(Outcome, Blow, Instigator, GetOwner()->GetActorLocation());
	return Outcome;
}

FHitOutcome UVitalsComponent::ApplyMelee(float Damage, bool bFromBehind, AController* Instigator, const FVector& Location, const FVector& Direction, bool bAnswer)
{
	check(GetOwner()->HasAuthority());
	const FHitOutcome Outcome = bFromBehind ? State.Kill() : State.ApplyDamage(Damage, GetParams());
	FDeathBlow Blow;
	Blow.Location = Location;
	Blow.Direction = Direction;
	Blow.Section = EDamageSection::Body;
	Blow.Weapon = EWeaponKind::Melee;
	Blow.bFromBehind = bFromBehind;
	Blow.bAnswer = bAnswer;
	FinishHit(Outcome, Blow, Instigator, Location);
	return Outcome;
}

void UVitalsComponent::ApplyFall()
{
	check(GetOwner()->HasAuthority());
	if (State.IsDead())
	{
		return;
	}
	State.Kill();
	AController* Attacker = LastAttacker.Get();
	FDeathBlow Blow;
	Blow.Location = GetOwner()->GetActorLocation();
	Blow.Direction = FVector::DownVector;
	Blow.bFell = true;
	Blow.Section = EDamageSection::Body;
	Blow.Weapon = Attacker ? LastWeapon : EWeaponKind::None;
	Blow.Killer = Attacker ? Attacker->GetPawn() : nullptr;
	DeathBlow = Blow;
	PushReplicated(); // No blood or hit sound: nothing hit them.
	OnDeath.Broadcast(Attacker);
}

void UVitalsComponent::FinishHit(const FHitOutcome& Outcome, FDeathBlow Blow, AController* Instigator, const FVector& BloodLocation)
{
	const bool bDamaged = Outcome.ShieldDamage + Outcome.HealthDamage > 0.f;
	if (Instigator && bDamaged)
	{
		Attackers.AddUnique(Instigator);
		LastAttacker = Instigator;
		LastWeapon = Blow.Weapon;
	}
	if (Outcome.bKilled)
	{
		Blow.Killer = Instigator ? Instigator->GetPawn() : nullptr;
		DeathBlow = Blow;
	}
	PushReplicated();
	Multicast_HitCue(uint8(HitCueFor(Outcome)), Blow.Location, Instigator ? Instigator->GetPawn() : nullptr, Outcome.bKilled);
	if (bDamaged)
	{
		Multicast_Blood(BloodLocation, Blow.Direction);
	}
	if (Outcome.bKilled)
	{
		OnDeath.Broadcast(Instigator);
	}
}

void UVitalsComponent::PushReplicated()
{
	Shield = State.Shield;
	const bool bWasDead = bDead;
	bDead = State.IsDead();
	if (bWasDead != bDead)
	{
		OnDeadChanged.Broadcast();
	}
}

void UVitalsComponent::OnRep_Dead()
{
	OnDeadChanged.Broadcast();
}

void UVitalsComponent::Multicast_HitCue_Implementation(uint8 Cue, FVector_NetQuantize Location, APawn* Shooter, bool bKilled)
{
	if (Shooter != GetOwner() && GetWorld()->IsPlayingReplay())
	{
		ASweepSnipeReplayController::NoteHit(*GetWorld(), Shooter, bKilled, static_cast<EHitCue>(Cue) == EHitCue::Headshot);
	}
	ShotAudio::PlayHit(GetWorld(), static_cast<EHitCue>(Cue), Location, Shooter);
	if (const EHitCue What = static_cast<EHitCue>(Cue); What == EHitCue::ShieldHit || What == EHitCue::ShieldBreak)
	{
		ParticleEffects::PlayShield(*GetOwner(), Location, What == EHitCue::ShieldBreak);
	}
}

void UVitalsComponent::Multicast_Blood_Implementation(FVector_NetQuantize Location, FVector_NetQuantizeNormal Direction)
{
	ABloodSpray::Burst(GetWorld(), Location, Direction);
	OnHurt.Broadcast(Location, Direction);
}

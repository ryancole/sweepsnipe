// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/VitalsComponent.h"
#include "Net/UnrealNetwork.h"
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
	DOREPLIFETIME(UVitalsComponent, bDead);
}

void UVitalsComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner()->HasAuthority())
	{
		ResetVitals();
	}
	else
	{
		SetComponentTickEnabled(false);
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
	PushReplicated();
}

float UVitalsComponent::GetShieldFraction() const
{
	const float MaxShield = USweepSnipeSettings::Get().MaxShield;
	return MaxShield > 0.f ? FMath::Clamp(Shield / MaxShield, 0.f, 1.f) : 0.f;
}

void UVitalsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetOwner()->HasAuthority() && !State.IsDead())
	{
		State.Regenerate(DeltaTime, GetParams());
		PushReplicated();
	}
}

FHitOutcome UVitalsComponent::ApplyHit(EDamageSection Section, float DamageScale, AController* Instigator)
{
	check(GetOwner()->HasAuthority());
	const FHitOutcome Outcome = State.ApplyHit(Section, GetParams(), DamageScale);
	PushReplicated();
	if (Outcome.bKilled)
	{
		OnDeath.Broadcast(Instigator);
	}
	return Outcome;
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

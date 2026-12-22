// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapons/GrenadeComponent.h"
#include "Combat/GrenadeMath.h"
#include "Combat/SweepSnipeSimSubsystem.h"
#include "Combat/VitalsComponent.h"
#include "Effects/ShotAudio.h"
#include "Engine/World.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Settings/SweepSnipeSettings.h"
#include "Weapons/SniperRifleComponent.h"
#include "Weapons/StickyGrenade.h"

namespace
{
	/** Server tolerance on the time a throw takes, for network jitter. */
	constexpr double ServerThrowTolerance = 0.1;

	/** Where it leaves the hand, relative to the eye along the aim: forward, left and down, in cm. */
	constexpr float HandForwardCm = 35.f;
	constexpr float HandLeftCm = 15.f;
	constexpr float HandDownCm = 10.f;
}

UGrenadeComponent::UGrenadeComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UGrenadeComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UGrenadeComponent, Count, COND_OwnerOnly);
}

void UGrenadeComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner()->HasAuthority())
	{
		Count = USweepSnipeSettings::Get().GrenadesAtSpawn;
		if (USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>())
		{
			TickHandle = Sim->OnSimTick.AddUObject(this, &UGrenadeComponent::OnSimTick);
		}
	}
}

void UGrenadeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>())
	{
		Sim->OnSimTick.Remove(TickHandle);
	}
	Super::EndPlay(EndPlayReason);
}

bool UGrenadeComponent::IsThrowing() const
{
	return GetWorld()->GetTimeSeconds() - ThrowStartTime < USweepSnipeSettings::Get().GrenadeThrowSeconds;
}

bool UGrenadeComponent::IsThrowingForServer() const
{
	return GetWorld()->GetTimeSeconds() - ServerThrowStartTime < USweepSnipeSettings::Get().GrenadeThrowSeconds - ServerThrowTolerance;
}

float UGrenadeComponent::GetThrowAlpha() const
{
	return IsThrowing() ? float((GetWorld()->GetTimeSeconds() - ThrowStartTime) / USweepSnipeSettings::Get().GrenadeThrowSeconds) : 0.f;
}

bool UGrenadeComponent::CanThrow() const
{
	const UVitalsComponent* Vitals = GetOwner()->FindComponentByClass<UVitalsComponent>();
	const USniperRifleComponent* Rifle = GetOwner()->FindComponentByClass<USniperRifleComponent>();
	return Count > 0 && (!Vitals || !Vitals->IsDead()) && (!Rifle || !Rifle->IsReloading()) && ASweepSnipeGameState::IsCombatAllowed(GetWorld());
}

void UGrenadeComponent::PressThrow()
{
	if (IsThrowing() || !CanThrow())
	{
		return;
	}
	ThrowStartTime = GetWorld()->GetTimeSeconds();
	if (USniperRifleComponent* Rifle = GetOwner()->FindComponentByClass<USniperRifleComponent>())
	{
		Rifle->LeaveScope();
	}
	ShotAudio::Play2D(GetWorld(), USweepSnipeSettings::Get().GrenadeThrowSound);
	Server_Throw();
}

void UGrenadeComponent::Server_Throw_Implementation()
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || bReleasePending || IsThrowingForServer() || !CanThrow())
	{
		return;
	}
	double RoundTrip = 0.0;
	if (const APlayerState* PlayerState = Pawn->GetPlayerState())
	{
		RoundTrip = PlayerState->GetPingInMilliseconds() / 1000.0;
	}
	ServerThrowStartTime = GetWorld()->GetTimeSeconds();
	ReleaseTime = ServerThrowStartTime + FMath::Max(0.0, USweepSnipeSettings::Get().GrenadeReleaseSeconds - RoundTrip);
	bReleasePending = true;
}

void UGrenadeComponent::OnSimTick(const FSweepSnipeSimTick& SimTick)
{
	if (bReleasePending && GetWorld()->GetTimeSeconds() >= ReleaseTime)
	{
		bReleasePending = false;
		Release();
	}
}

void UGrenadeComponent::Release()
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || !Pawn->GetController() || !CanThrow())
	{
		return; // Died, or the round ended, before letting go. The grenade isn't spent.
	}
	--Count;

	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const FRotator Aim = Pawn->GetController()->GetControlRotation();
	const FVector Eye = Pawn->GetPawnViewLocation();
	const FVector Hand = Eye + FRotationMatrix(Aim).TransformVector(FVector(HandForwardCm, -HandLeftCm, -HandDownCm));

	// Against a wall the hand would be inside it.
	SweepSnipe::Ballistics::FWorldHit Hit;
	const FVector Start = AStickyGrenade::SweepWorld(*GetWorld(), Eye, Hand, Hit) ? Hit.Location : Hand;
	const FVector Velocity = SweepSnipe::Grenades::ThrowDirection(Aim, Settings.GrenadeThrowPitchDegrees) * Settings.WuToCm(Settings.GrenadeThrowSpeedWU);
	AStickyGrenade::Throw(*GetWorld(), Pawn, Start, Velocity);
}

bool UGrenadeComponent::HasRoom() const
{
	const UVitalsComponent* Vitals = GetOwner()->FindComponentByClass<UVitalsComponent>();
	return Count < USweepSnipeSettings::Get().MaxGrenades && (!Vitals || !Vitals->IsDead());
}

void UGrenadeComponent::PickUp()
{
	++Count;
	Client_PickedUp();
}

void UGrenadeComponent::Client_PickedUp_Implementation()
{
	ShotAudio::Play2D(GetWorld(), USweepSnipeSettings::Get().GrenadePickupSound);
}

void UGrenadeComponent::ConfirmHit(bool bKilled)
{
	Client_HitConfirmed(bKilled);
}

void UGrenadeComponent::Client_HitConfirmed_Implementation(bool bKilled)
{
	LastHitConfirmTime = GetWorld()->GetTimeSeconds();
	bLastHitKill = bKilled;
}

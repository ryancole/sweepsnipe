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
#include "Player/LocalPlayer.h"
#include "Replay/SweepSnipeReplayController.h"
#include "Settings/SweepSnipeSettings.h"
#include "Weapons/MeleeComponent.h"
#include "Weapons/GunComponent.h"
#include "Weapons/StickyGrenade.h"
#include "Weapons/WeaponSlotsComponent.h"

namespace
{
	/** Server tolerance on the time a throw takes, for network jitter. */
	constexpr double ServerThrowTolerance = 0.1;

	/** Where it leaves the hand, relative to the eye along the aim: forward, left and down, in cm. */
	constexpr float HandForwardCm = 35.f;
	constexpr float HandLeftCm = 15.f;
	constexpr float HandDownCm = 10.f;

	/** Others see the arm swing for at least this long, however little of the wait the thrower's ping leaves. */
	constexpr float MinShownReleaseSeconds = 0.1f;
}

UGrenadeComponent::UGrenadeComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UGrenadeComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UGrenadeComponent, Count);
	DOREPLIFETIME_CONDITION(UGrenadeComponent, PickedUpTime, COND_ReplayOnly);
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

float UGrenadeComponent::GetThrowTime() const
{
	return IsThrowing() ? float(GetWorld()->GetTimeSeconds() - ThrowStartTime) : 0.f;
}

void UGrenadeComponent::GetShownThrow(float& OutTime, float& OutReleaseSeconds, float& OutThrowSeconds) const
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	OutReleaseSeconds = ShownReleaseSeconds;
	OutThrowSeconds = ShownReleaseSeconds + FMath::Max(Settings.GrenadeThrowSeconds - Settings.GrenadeReleaseSeconds, 0.f);
	const double Time = GetWorld()->GetTimeSeconds() - ShownThrowStartTime;
	OutTime = Time < OutThrowSeconds ? float(Time) : 0.f;
}

FVector UGrenadeComponent::GetHandLocation(const FVector& Eye, const FRotator& Aim)
{
	return Eye + FRotationMatrix(Aim).TransformVector(FVector(HandForwardCm, -HandLeftCm, -HandDownCm));
}

bool UGrenadeComponent::CanThrow() const
{
	const UVitalsComponent* Vitals = GetOwner()->FindComponentByClass<UVitalsComponent>();
	const UGunComponent* Gun = UWeaponSlotsComponent::HeldGunOf(GetOwner());
	return Count > 0 && (!Vitals || !Vitals->IsDead()) && (!Gun || !Gun->IsReloading()) && ASweepSnipeGameState::IsCombatAllowed(GetWorld());
}

void UGrenadeComponent::PressThrow()
{
	const UMeleeComponent* Melee = GetOwner()->FindComponentByClass<UMeleeComponent>();
	const UWeaponSlotsComponent* Slots = GetOwner()->FindComponentByClass<UWeaponSlotsComponent>();
	if (IsThrowing() || !CanThrow() || (Melee && Melee->IsAttacking()) || (Slots && Slots->IsSwitching()))
	{
		return;
	}
	ThrowStartTime = GetWorld()->GetTimeSeconds();
	ShowThrow(USweepSnipeSettings::Get().GrenadeReleaseSeconds);
	if (UGunComponent* Gun = UWeaponSlotsComponent::HeldGunOf(GetOwner()))
	{
		Gun->LeaveScope();
	}
	if (SweepSnipe::IsLocalHuman(GetOwner()))
	{
		ShotAudio::Play2D(GetWorld(), USweepSnipeSettings::Get().GrenadeThrowSound);
	}
	Server_Throw();
}

void UGrenadeComponent::Server_Throw_Implementation()
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const UMeleeComponent* Melee = GetOwner()->FindComponentByClass<UMeleeComponent>();
	const UWeaponSlotsComponent* Slots = GetOwner()->FindComponentByClass<UWeaponSlotsComponent>();
	if (!Pawn || bReleasePending || IsThrowingForServer() || !CanThrow() || (Melee && Melee->IsAttackingForServer()) || (Slots && Slots->IsSwitchingForServer()))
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
	Multicast_ThrowStarted(float(ReleaseTime - ServerThrowStartTime));
}

void UGrenadeComponent::Multicast_ThrowStarted_Implementation(float ReleaseSeconds)
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (Pawn && Pawn->IsLocallyControlled())
	{
		return; // The thrower's began when they pressed the key.
	}
	ShowThrow(FMath::Max(ReleaseSeconds, MinShownReleaseSeconds));
}

void UGrenadeComponent::ShowThrow(float ReleaseSeconds)
{
	ShownThrowStartTime = GetWorld()->GetTimeSeconds();
	ShownReleaseSeconds = ReleaseSeconds;
	ShownThrowCountLeft = FMath::Max(Count - 1, 0);
}

int32 UGrenadeComponent::GetCountOnBelt() const
{
	// The server takes it off the count as it leaves the hand, which this machine hears of a little before or after showing it.
	float Time, ReleaseSeconds, ThrowSeconds;
	GetShownThrow(Time, ReleaseSeconds, ThrowSeconds);
	const bool bThrowing = GetWorld()->GetTimeSeconds() - ShownThrowStartTime < ThrowSeconds;
	return bThrowing ? FMath::Min(Count, ShownThrowCountLeft) : Count;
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
		return; // Died, or the match ended, before letting go. The grenade isn't spent.
	}
	--Count;

	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const FRotator Aim = Pawn->GetController()->GetControlRotation();
	const FVector Eye = Pawn->GetPawnViewLocation();
	const FVector Hand = GetHandLocation(Eye, Aim);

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
	PickedUpTime = SweepSnipe::Replay::GetRecordingTime(*GetWorld()).Get(-1.f);
	Client_PickedUp();
}

void UGrenadeComponent::OnRep_PickedUpTime()
{
	if (SweepSnipe::IsWatched(GetOwner()) && ASweepSnipeReplayController::IsNow(*GetWorld(), PickedUpTime))
	{
		ShotAudio::Play2D(GetWorld(), USweepSnipeSettings::Get().GrenadePickupSound);
	}
}

void UGrenadeComponent::Client_PickedUp_Implementation()
{
	if (SweepSnipe::IsLocalHuman(GetOwner())) // A bot's client calls run on the server.
	{
		ShotAudio::Play2D(GetWorld(), USweepSnipeSettings::Get().GrenadePickupSound);
	}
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

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapons/MeleeComponent.h"
#include "Combat/DamageSectionsComponent.h"
#include "Combat/Knock.h"
#include "Combat/MeleeMath.h"
#include "Combat/SweepSnipeSimSubsystem.h"
#include "Combat/VitalsComponent.h"
#include "Effects/Corpse.h"
#include "Effects/ShotAudio.h"
#include "Engine/World.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "Player/LocalPlayer.h"
#include "Settings/SweepSnipeSettings.h"
#include "Weapons/GrenadeComponent.h"
#include "Weapons/GunComponent.h"
#include "Weapons/WeaponSlotsComponent.h"

using namespace SweepSnipe;
using namespace SweepSnipe::Ballistics;

DEFINE_LOG_CATEGORY_STATIC(LogMelee, Log, All);

namespace
{
	/** Server tolerance on how long a swing or a lunge takes, for network jitter. */
	constexpr double ServerMeleeTolerance = 0.1;

	/** A swing whose blow hasn't come this long after it should have isn't coming. */
	constexpr double LostStrikeSeconds = 0.3;

	/** A lunge goes on until the blow lands, but no longer than this past when it should: after a hitch the server wouldn't allow it. */
	constexpr double LungeOverrunSeconds = 0.05;

	/** The lunge stops with the two players' middles this far apart: just short of touching. */
	constexpr double LungeStopCm = 85.0;

	/** How much further than a lunge reaches the server lets one start, since it sees both players elsewhere. */
	constexpr float ServerLungeSlackCm = 200.f;

	/** The attacker may look this much away from who they went for, or pass this steeply over them, and still hit. */
	constexpr double StrikeFollowDegrees = 60.0;
}

UMeleeComponent::UMeleeComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UMeleeComponent::BeginPlay()
{
	Super::BeginPlay();
	if (USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>())
	{
		TickHandle = Sim->OnSimTick.AddUObject(this, &UMeleeComponent::OnSimTick);
	}
}

void UMeleeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>())
	{
		Sim->OnSimTick.Remove(TickHandle);
	}
	Super::EndPlay(EndPlayReason);
}

float UMeleeComponent::GetSwingTime() const
{
	const double Time = GetWorld()->GetTimeSeconds() - SwingStartTime;
	// Never quite 0 while attacking, so the frame it starts in counts.
	return Time < USweepSnipeSettings::Get().MeleeSeconds ? FMath::Max(float(Time), UE_KINDA_SMALL_NUMBER) : 0.f;
}

bool UMeleeComponent::IsAttackingForServer() const
{
	return GetWorld()->GetTimeSeconds() - ServerSwingStartTime < USweepSnipeSettings::Get().MeleeSeconds - ServerMeleeTolerance;
}

bool UMeleeComponent::CanAttack() const
{
	const UVitalsComponent* Vitals = GetOwner()->FindComponentByClass<UVitalsComponent>();
	return (!Vitals || !Vitals->IsDead()) && ASweepSnipeGameState::IsCombatAllowed(GetWorld());
}

bool UMeleeComponent::IsReady() const
{
	const UGrenadeComponent* Grenades = GetOwner()->FindComponentByClass<UGrenadeComponent>();
	const UWeaponSlotsComponent* Slots = GetOwner()->FindComponentByClass<UWeaponSlotsComponent>();
	return !IsAttacking() && CanAttack() && (!Grenades || !Grenades->IsThrowing()) && (!Slots || !Slots->IsSwitching());
}

FAimSample UMeleeComponent::GetView() const
{
	FAimSample View;
	const APawn* Pawn = Cast<APawn>(GetOwner());
	View.Origin = Pawn ? Pawn->GetPawnViewLocation() : GetOwner()->GetActorLocation();
	View.Direction = Pawn && Pawn->GetController() ? Pawn->GetController()->GetControlRotation().Vector() : GetOwner()->GetActorForwardVector();
	return View;
}

FAimSample UMeleeComponent::GetStrikeView() const
{
	FAimSample View = GetView();
	if (const AActor* Target = StrikeTarget.Get())
	{
		// At their middle, or as near to level as their height allows.
		FVector At = Target->GetActorLocation();
		const double HalfHeight = 0.7 * Target->GetSimpleCollisionHalfHeight();
		At.Z = FMath::Clamp(View.Origin.Z, At.Z - HalfHeight, At.Z + HalfHeight);
		const FVector Toward = (At - View.Origin).GetSafeNormal();
		if (FVector::DotProduct(Toward, View.Direction) >= FMath::Cos(FMath::DegreesToRadians(StrikeFollowDegrees)))
		{
			View.Direction = Toward;
		}
	}
	return View;
}

bool UMeleeComponent::IsBlocked(const FVector& From, const FVector& To) const
{
	// By the same things that stop bullets.
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(SweepSnipeMelee), /*bTraceComplex*/ true, GetOwner());
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	return GetWorld()->LineTraceTestByObjectType(From, To, Objects, Params);
}

// ---------------------------------------------------------------------------------------------------------------------
// Attacker

void UMeleeComponent::PressMelee()
{
	const USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>();
	if (!Sim || !IsReady())
	{
		return;
	}
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	StartSwing();
	bStrikePending = true;

	// Lunge at whoever is in front and near enough, but not already in reach.
	LungeTarget = nullptr;
	StrikeTarget = nullptr;
	TArray<FSectionCapsule> Capsules;
	Sim->GatherCapsules(-1.0, GetOwner(), Capsules);
	const TOptional<Melee::FReached> Reached = Melee::FindTarget(GetView(), Settings.WuToCm(Settings.MeleeLungeRangeWU), Settings.MeleeLungeAngleDegrees, Capsules,
		[this](const FVector& From, const FVector& To) { return IsBlocked(From, To); });
	const UDamageSectionsComponent* Target = Reached ? Sim->GetTarget(Reached->TargetIndex) : nullptr;
	if (Target)
	{
		LungeTarget = Target->GetOwner();
		StrikeTarget = Target->GetOwner();
	}

	Server_Swing();
}

void UMeleeComponent::StartSwing()
{
	SwingStartTime = GetWorld()->GetTimeSeconds();
	if (UGunComponent* Gun = UWeaponSlotsComponent::HeldGunOf(GetOwner()))
	{
		Gun->InterruptReload();
		const APawn* Pawn = Cast<APawn>(GetOwner());
		if (Pawn && Pawn->IsLocallyControlled())
		{
			Gun->LeaveScope();
		}
	}
	const FSoftObjectPath& Sound = USweepSnipeSettings::Get().MeleeSwingSound;
	if (IsFirstPerson(GetOwner()))
	{
		ShotAudio::Play2D(GetWorld(), Sound);
	}
	else
	{
		ShotAudio::PlayAttached(Sound, GetOwner()->GetRootComponent());
	}
}

FVector UMeleeComponent::UpdateLunge()
{
	const AActor* Target = LungeTarget.Get();
	if (!Target)
	{
		return FVector::ZeroVector;
	}
	// Until the blow lands, or there's nowhere left to go.
	const UVitalsComponent* Theirs = Target->FindComponentByClass<UVitalsComponent>();
	const FVector Toward = Target->GetActorLocation() - GetOwner()->GetActorLocation();
	const bool bOver = !bStrikePending || GetWorld()->GetTimeSeconds() - SwingStartTime > USweepSnipeSettings::Get().MeleeHitSeconds + LungeOverrunSeconds;
	if (bOver || !CanAttack() || (Theirs && Theirs->IsDead()) || Toward.Size2D() <= LungeStopCm)
	{
		LungeTarget = nullptr;
		return FVector::ZeroVector;
	}
	return Toward.GetSafeNormal2D();
}

void UMeleeComponent::OnSimTick(const FSweepSnipeSimTick& SimTick)
{
	if (!bStrikePending)
	{
		return;
	}
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || !Pawn->IsLocallyControlled() || !CanAttack())
	{
		bStrikePending = false;
		return;
	}
	if (SimTick.Time - SwingStartTime < USweepSnipeSettings::Get().MeleeHitSeconds)
	{
		return;
	}
	bStrikePending = false;
	const FAimSample View = GetStrikeView();
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	Server_Strike(View.Origin, View.Direction, GameState ? GameState->GetServerWorldTimeSeconds() : 0.0);
}

// ---------------------------------------------------------------------------------------------------------------------
// Server

void UMeleeComponent::Server_Swing_Implementation()
{
	const UGrenadeComponent* Grenades = GetOwner()->FindComponentByClass<UGrenadeComponent>();
	const UWeaponSlotsComponent* Slots = GetOwner()->FindComponentByClass<UWeaponSlotsComponent>();
	if (IsAttackingForServer() || !CanAttack() || (Grenades && Grenades->IsThrowingForServer()) || (Slots && Slots->IsSwitchingForServer()))
	{
		return;
	}
	ServerSwingStartTime = GetWorld()->GetTimeSeconds();
	bServerStrikePending = true;
	Multicast_Swing();
}

bool UMeleeComponent::IsStrikeComing() const
{
	return bServerStrikePending && GetWorld()->GetTimeSeconds() - ServerSwingStartTime < USweepSnipeSettings::Get().MeleeHitSeconds + LostStrikeSeconds;
}

bool UMeleeComponent::AllowLunge()
{
	// Moves can arrive just before the swing they belong to, so this goes by the lunge alone: one per attack, no longer
	// than one takes, and only toward someone.
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - ServerLungeStartTime >= Settings.MeleeSeconds - ServerMeleeTolerance)
	{
		const USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>();
		if (!Sim || !CanAttack())
		{
			return false;
		}
		TArray<FSectionCapsule> Capsules;
		Sim->GatherCapsules(-1.0, GetOwner(), Capsules);
		const float Furthest = Settings.WuToCm(Settings.MeleeLungeRangeWU) + ServerLungeSlackCm;
		if (!Melee::FindTarget(GetView(), Furthest, 180.f, Capsules, [](const FVector&, const FVector&) { return false; }))
		{
			return false;
		}
		ServerLungeStartTime = Now;
	}
	return Now - ServerLungeStartTime <= Settings.MeleeHitSeconds + ServerMeleeTolerance;
}

UMeleeComponent::FStrike UMeleeComponent::FindStrike(const FAimSample& View, double Time) const
{
	FStrike Strike;
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>();
	TArray<FSectionCapsule> Capsules;
	Sim->GatherCapsules(Time, GetOwner(), Capsules);
	const TOptional<Melee::FReached> Reached = Melee::FindTarget(View, Settings.WuToCm(Settings.MeleeReachWU), Settings.MeleeAngleDegrees, Capsules,
		[this](const FVector& From, const FVector& To) { return IsBlocked(From, To); });
	const UDamageSectionsComponent* Target = Reached ? Sim->GetTarget(Reached->TargetIndex) : nullptr;
	if (Target)
	{
		Strike.Victim = Target->GetOwner()->FindComponentByClass<UVitalsComponent>();
		Strike.Location = Reached->Location;
		Strike.Direction = (Reached->Location - View.Origin).GetSafeNormal(UE_SMALL_NUMBER, View.Direction);
		Strike.bFromBehind = Melee::IsFromBehind(Strike.Direction, Target->GetFacingAtTime(Time), Settings.MeleeBehindAngleDegrees);
	}
	return Strike;
}

void UMeleeComponent::Server_Strike_Implementation(FVector_NetQuantize100 Origin, FVector_NetQuantizeNormal Direction, double ClientServerTime)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>();
	if (!Pawn || !Sim || !bServerStrikePending)
	{
		return; // Its swing was refused, or it has already landed.
	}
	bServerStrikePending = false;

	FAimSample View;
	View.Origin = Origin;
	View.Direction = Direction.GetSafeNormal();
	if (!CanAttack() || GetWorld()->GetTimeSeconds() - ServerSwingStartTime < Settings.MeleeHitSeconds - ServerMeleeTolerance
		|| View.Origin.ContainsNaN() || View.Direction.ContainsNaN() || View.Direction.IsZero()
		|| FVector::Dist(View.Origin, Pawn->GetPawnViewLocation()) > Settings.MaxViewOriginErrorCm)
	{
		UE_LOG(LogMelee, Verbose, TEXT("Rejected a blow by %s"), *GetOwner()->GetName());
		return;
	}

	const double Now = Sim->GetTickIndex() * double(Sim->GetTickSeconds());
	const FStrike Strike = FindStrike(View, Now - Sim->GetRewindSeconds(*Pawn, ClientServerTime));
	if (!Strike.Victim)
	{
		// Whatever is lying there gets it instead.
		Knock::PushFromMelee(*GetWorld(), View);
		Multicast_HitNobody(View.Origin, View.Direction);
		return;
	}

	// If this kills someone whose own blow is on its way here, neither was first: theirs lands too. Worked out beforehand,
	// while they're both alive.
	UMeleeComponent* Theirs = Strike.Victim->GetOwner()->FindComponentByClass<UMeleeComponent>();
	const FStrike Answer = Theirs && Theirs->IsStrikeComing() ? Theirs->FindStrike(Theirs->GetView(), Now) : FStrike();
	if (Land(Strike, false) && Answer.Victim && Answer.Victim->GetOwner() == GetOwner())
	{
		Theirs->bServerStrikePending = false;
		Theirs->Land(Answer, true);
	}
}

bool UMeleeComponent::Land(const FStrike& Strike, bool bAnswer)
{
	if (Strike.Victim->IsDead())
	{
		return false;
	}
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const FHitOutcome Outcome = Strike.Victim->ApplyMelee(USweepSnipeSettings::Get().MeleeDamage, Strike.bFromBehind,
		Pawn ? Pawn->GetController() : nullptr, Strike.Location, Strike.Direction, bAnswer);
	UE_LOG(LogMelee, Verbose, TEXT("%s hits %s%s%s"), *GetOwner()->GetName(), *Strike.Victim->GetOwner()->GetName(),
		Strike.bFromBehind ? TEXT(" from behind") : TEXT(""), Outcome.bKilled ? TEXT(": killed") : TEXT(""));
	Multicast_Landed(Strike.Location);
	Client_HitConfirmed(Outcome.bKilled, Strike.bFromBehind);
	return Outcome.bKilled;
}

// ---------------------------------------------------------------------------------------------------------------------
// Clients

void UMeleeComponent::Multicast_Swing_Implementation()
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || !Pawn->IsLocallyControlled()) // The attacker's began when they pressed the key.
	{
		StartSwing();
	}
}

void UMeleeComponent::Multicast_Landed_Implementation(FVector_NetQuantize Location)
{
	ShotAudio::PlayAt(GetWorld(), USweepSnipeSettings::Get().MeleeHitSound, Location);
}

void UMeleeComponent::Multicast_HitNobody_Implementation(FVector_NetQuantize10 Origin, FVector_NetQuantizeNormal Direction)
{
	FAimSample View;
	View.Origin = Origin;
	View.Direction = Direction;
	ACorpse::PushRiflesFromMelee(GetWorld(), View);
}

void UMeleeComponent::Client_HitConfirmed_Implementation(bool bKilled, bool bFromBehind)
{
	LastHitConfirmTime = GetWorld()->GetTimeSeconds();
	bLastHitKill = bKilled;
	bLastHitFromBehind = bFromBehind;
}

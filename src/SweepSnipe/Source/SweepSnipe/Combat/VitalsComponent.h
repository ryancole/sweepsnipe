// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/CombatCues.h"
#include "Combat/Vitals.h"
#include "Engine/NetSerialization.h"
#include "VitalsComponent.generated.h"

class APawn;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnVitalsDeath, AController* /*Killer*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnVitalsHurt, const FVector& /*Location*/, const FVector& /*Direction*/);

/** What someone was killed with. */
UENUM()
enum class EWeaponKind : uint8
{
	None,
	Rifle,
	Grenade,
	Rocket,
	Melee,
};

/** The hit that killed someone, so clients can knock the ragdoll the right way and show the victim their killer. */
USTRUCT()
struct FDeathBlow
{
	GENERATED_BODY()

	UPROPERTY()
	FVector_NetQuantize Location;

	/** The bullet's flight direction, or away from the explosion. */
	UPROPERTY()
	FVector_NetQuantizeNormal Direction;

	UPROPERTY()
	EDamageSection Section = EDamageSection::None;

	/** What with. */
	UPROPERTY()
	EWeaponKind Weapon = EWeaponKind::None;

	/** The damage section a bullet hit, as an index into the settings' DamageSections; NoPart if unknown. */
	UPROPERTY()
	uint8 Part = NoPart;
	static constexpr uint8 NoPart = MAX_uint8;

	/** They fell off the map: nothing hit them just now. */
	UPROPERTY()
	bool bFell = false;

	/** Server: from someone its victim had just killed, their blows having crossed (see UMeleeComponent). */
	bool bAnswer = false;

	/** Server: a rifle shot fired without looking through the scope. */
	bool bNoScope = false;

	/** Server: a melee attack from behind. */
	bool bFromBehind = false;

	/** Server: a grenade that was stuck to them. */
	bool bStuck = false;

	/** Who fired, threw or swung it; null if they have no pawn any more. */
	UPROPERTY()
	TObjectPtr<APawn> Killer;
};

/**
 * Shield over hidden health, run on the server. Only the shield (and whether you're dead) replicates: health is never
 * shown to anyone.
 */
UCLASS(ClassGroup = (SweepSnipe), meta = (BlueprintSpawnableComponent))
class SWEEPSNIPE_API UVitalsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UVitalsComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server: apply a damage-section hit at Location from a bullet flying along Direction, and play its hit cue on every client. bNoScope and Part (which section, an index into the settings' DamageSections) are for the death blow. */
	SweepSnipe::FHitOutcome ApplyHit(EDamageSection Section, float DamageScale, AController* Instigator, const FVector& Location, const FVector& Direction, bool bNoScope = false, int32 Part = INDEX_NONE);

	/** Server: apply an explosion at Center that throws this target along Direction. Lethal ones ignore Damage and any shield. bStuck is for the death blow. */
	SweepSnipe::FHitOutcome ApplyBlast(float Damage, bool bLethal, AController* Instigator, const FVector& Center, const FVector& Direction, EWeaponKind Weapon, bool bStuck = false);

	/** Server: apply a melee attack. From behind it kills through any shield. bAnswer is for the death blow. */
	SweepSnipe::FHitOutcome ApplyMelee(float Damage, bool bFromBehind, AController* Instigator, const FVector& Location, const FVector& Direction, bool bAnswer);

	/**
	 * Server: dead from falling off the map. Whoever last hurt them gets the kill, with what they did it with, unless
	 * they've recovered since: jumping doesn't deny it.
	 */
	void ApplyFall();

	/** Server: back to full shield and health. */
	void ResetVitals();

	float GetShield() const { return Shield; }
	float GetShieldFraction() const;
	bool IsDead() const { return bDead; }

	/** The killing hit. Valid while dead; set before OnDeadChanged fires. */
	const FDeathBlow& GetDeathBlow() const { return DeathBlow; }

	/** Server only: health is not replicated. */
	float GetHealthServer() const { return State.Health; }

	/** Server: everyone whose damage this target hasn't fully recovered from, first to last. Whoever kills it is among them. */
	TArray<AController*> GetAttackers() const;

	/** Without a shield, damage goes straight to health and bullets pass through (useful for range targets). */
	UPROPERTY(EditAnywhere, Category = "Vitals")
	bool bHasShield = true;

	FOnVitalsDeath OnDeath;
	FSimpleMulticastDelegate OnDeadChanged;
	/** Everywhere, for show: a hit did damage. May get lost on the way. */
	FOnVitalsHurt OnHurt;

protected:
	virtual void BeginPlay() override;

private:
	SweepSnipe::FVitalsParams GetParams() const;
	void PushReplicated();
	/** Replicate what a hit did, play its cue, bleed at BloodLocation and report a death. Blow is the death blow if it killed; its killer is filled in here. */
	void FinishHit(const SweepSnipe::FHitOutcome& Outcome, FDeathBlow Blow, AController* Instigator, const FVector& BloodLocation);

	UFUNCTION()
	void OnRep_Dead();

	/** Hit sound where the hit landed, and what the shield does; the shooter also hears it 2D. Whoever watches a replay gets the hit marker from it. Cosmetic, so unreliable. */
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_HitCue(uint8 Cue, FVector_NetQuantize Location, APawn* Shooter, bool bKilled);

	/** Blood where damage was done, from a hit going along Direction. Cosmetic, so unreliable. */
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_Blood(FVector_NetQuantize Location, FVector_NetQuantizeNormal Direction);

	/** Owning client: low-shield warning and recharge sounds from the replicated shield. */
	void TickShieldCues(float DeltaTime);

	SweepSnipe::FVitals State;
	TArray<TWeakObjectPtr<AController>> Attackers;

	/** Who did damage last, and what with, for ApplyFall. */
	TWeakObjectPtr<AController> LastAttacker;
	EWeaponKind LastWeapon = EWeaponKind::None;

	SweepSnipe::FShieldCueTracker ShieldCues;

	UPROPERTY(Replicated)
	float Shield = 0.f;

	/** Changes together with bDead, so both arrive before OnRep_Dead runs. */
	UPROPERTY(Replicated)
	FDeathBlow DeathBlow;

	UPROPERTY(ReplicatedUsing = OnRep_Dead)
	bool bDead = false;
};

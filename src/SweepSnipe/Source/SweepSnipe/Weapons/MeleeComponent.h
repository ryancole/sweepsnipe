// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Combat/BallisticsMath.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "MeleeComponent.generated.h"

class UVitalsComponent;
struct FSweepSnipeSimTick;

/**
 * The melee attack: a blow with the rifle's stock, lunging at an opponent who is close and in front.
 *
 * Pressing the key starts the swing, and the lunge, at once on the attacker's screen. The blow lands MeleeHitSeconds later,
 * on a simulation tick: the client sends its view, and the server rewinds everyone to what it saw, as for a shot, and
 * decides who is hit. When a blow kills someone whose own is still on its way to the attacker, both land.
 */
UCLASS(ClassGroup = (SweepSnipe), meta = (BlueprintSpawnableComponent))
class SWEEPSNIPE_API UMeleeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMeleeComponent();

	/** Owning client: attack, if the hands are free. Interrupts a reload. */
	void PressMelee();

	/** Pressing the key now would attack. */
	bool IsReady() const;

	/** Hands busy with an attack, as this machine shows it. */
	bool IsAttacking() const { return GetSwingTime() > 0.f; }
	/** The same on the server, a little lenient about when it ends, for checking requests. */
	bool IsAttackingForServer() const;
	/** How long ago the current attack began on this machine; 0 for none. */
	float GetSwingTime() const;

	/** Owning client, once per move: which way to lunge now; zero for not at all. */
	FVector UpdateLunge();
	/** Server: whether a client's move may be part of a lunge. */
	bool AllowLunge();

	double GetLastHitConfirmTime() const { return LastHitConfirmTime; }
	bool WasLastHitKill() const { return bLastHitKill; }
	bool WasLastHitFromBehind() const { return bLastHitFromBehind; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** A blow that reaches someone. */
	struct FStrike
	{
		UVitalsComponent* Victim = nullptr;
		FVector Location = FVector::ZeroVector;
		FVector Direction = FVector::ForwardVector;
		bool bFromBehind = false;
	};

	bool CanAttack() const;
	/** From the eye, along the aim. */
	SweepSnipe::Ballistics::FAimSample GetView() const;
	/** GetView, but following StrikeTarget: whoever was in front when the key went down is still who it's aimed at. */
	SweepSnipe::Ballistics::FAimSample GetStrikeView() const;
	bool IsBlocked(const FVector& From, const FVector& To) const;
	void OnSimTick(const FSweepSnipeSimTick& SimTick);
	/** On this machine: show it, and put down whatever the hands were doing. */
	void StartSwing();

	// Server
	FStrike FindStrike(const SweepSnipe::Ballistics::FAimSample& View, double Time) const;
	/** Returns whether it killed. bAnswer: it's from someone its victim has just killed. */
	bool Land(const FStrike& Strike, bool bAnswer);
	bool IsStrikeComing() const;

	UFUNCTION(Server, Reliable)
	void Server_Swing();

	/** The blow lands now. ClientServerTime is the client's estimate of server time. */
	UFUNCTION(Server, Reliable)
	void Server_Strike(FVector_NetQuantize100 Origin, FVector_NetQuantizeNormal Direction, double ClientServerTime);

	UFUNCTION(NetMulticast, Reliable)
	void Multicast_Swing();

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_Landed(FVector_NetQuantize Location);

	/** For what each client simulates for itself: dropped rifles. */
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_HitNobody(FVector_NetQuantize10 Origin, FVector_NetQuantizeNormal Direction);

	UFUNCTION(Client, Unreliable)
	void Client_HitConfirmed(bool bKilled, bool bFromBehind);

	// Every machine
	double SwingStartTime = -1000.0;

	// Owning client
	bool bStrikePending = false;
	/** Until it gets there. */
	TWeakObjectPtr<AActor> LungeTarget;
	/** Who the attack is meant for, if anyone was near enough when it began. */
	TWeakObjectPtr<AActor> StrikeTarget;
	double LastHitConfirmTime = -1000.0;
	bool bLastHitKill = false;
	bool bLastHitFromBehind = false;

	// Server
	double ServerSwingStartTime = -1000.0;
	bool bServerStrikePending = false;
	double ServerLungeStartTime = -1000.0;

	FDelegateHandle TickHandle;
};

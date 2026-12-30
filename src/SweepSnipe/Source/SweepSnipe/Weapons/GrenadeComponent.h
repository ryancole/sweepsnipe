// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GrenadeComponent.generated.h"

struct FSweepSnipeSimTick;

/**
 * The sticky grenades a player carries, and throwing them.
 *
 * Pressing the key starts the throw at once on the thrower's screen and asks the server for the grenade, which leaves
 * the hand GrenadeReleaseSeconds later. The server takes the round trip out of that wait, so the grenade appears on
 * time for the thrower and the throw itself hides the latency. The server launches it from its own idea of the
 * thrower's view; clients send no positions.
 */
UCLASS(ClassGroup = (SweepSnipe), meta = (BlueprintSpawnableComponent))
class SWEEPSNIPE_API UGrenadeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGrenadeComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Owning client: throw one, if there's one to throw and the hands are free. */
	void PressThrow();

	/** Known to everyone: others see them on the belt. */
	int32 GetCount() const { return Count; }
	/** How many are on the belt, as this machine shows it: one being thrown leaves it when the throw begins. */
	int32 GetCountOnBelt() const;

	/** Server: alive, and carrying fewer than the most allowed. */
	bool HasRoom() const;
	/** Server: take one off the ground. */
	void PickUp();
	/** In a replay: when they last did. Negative before the first. */
	float GetPickedUpTime() const { return PickedUpTime; }

	/** Hands busy throwing, so the rifle can't be used. Known to the owning client and the server. */
	bool IsThrowing() const;
	/** The same on the server, a little lenient about when the throw ends, for checking requests. */
	bool IsThrowingForServer() const;
	/** How long ago the owner's current throw began; 0 when not throwing. */
	float GetThrowTime() const;

	/**
	 * The current throw as this machine shows it: how long ago it began (0 for none), when it lets go and when it ends.
	 * Others hear of it from the server, which lets go sooner than the thrower's screen does.
	 */
	void GetShownThrow(float& OutTime, float& OutReleaseSeconds, float& OutThrowSeconds) const;

	/** Where a grenade leaves the hand. */
	static FVector GetHandLocation(const FVector& Eye, const FRotator& Aim);

	/** Server: tell the thrower a grenade stuck to or hurt someone. */
	void ConfirmHit(bool bKilled);
	double GetLastHitConfirmTime() const { return LastHitConfirmTime; }
	bool WasLastHitKill() const { return bLastHitKill; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	bool CanThrow() const;
	/** On this machine. */
	void ShowThrow(float ReleaseSeconds);
	void OnSimTick(const FSweepSnipeSimTick& SimTick);
	void Release();

	UFUNCTION(Server, Reliable)
	void Server_Throw();

	/** For the throw others see. The grenade leaves the hand after ReleaseSeconds. */
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_ThrowStarted(float ReleaseSeconds);

	UFUNCTION(Client, Unreliable)
	void Client_HitConfirmed(bool bKilled);

	UFUNCTION(Client, Unreliable)
	void Client_PickedUp();

	UFUNCTION()
	void OnRep_PickedUpTime();

	UPROPERTY(Replicated)
	int32 Count = 0;

	/** Only replays get this: seconds into the replay when they last took one. The count doesn't tell, as one can be thrown at the same time. */
	UPROPERTY(ReplicatedUsing = OnRep_PickedUpTime)
	float PickedUpTime = -1.f;

	// Owning client
	double ThrowStartTime = -1000.0;
	double LastHitConfirmTime = -1000.0;
	bool bLastHitKill = false;

	// Every machine
	double ShownThrowStartTime = -1000.0;
	float ShownReleaseSeconds = 0.f;
	int32 ShownThrowCountLeft = 0;

	// Server
	double ServerThrowStartTime = -1000.0;
	double ReleaseTime = 0.0;
	bool bReleasePending = false;

	FDelegateHandle TickHandle;
};

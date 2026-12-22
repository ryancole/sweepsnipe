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

	int32 GetCount() const { return Count; }

	/** Server: alive, and carrying fewer than the most allowed. */
	bool HasRoom() const;
	/** Server: take one off the ground. */
	void PickUp();

	/** Hands busy throwing, so the rifle can't be used. Known to the owning client and the server. */
	bool IsThrowing() const;
	/** The same on the server, a little lenient about when the throw ends, for checking requests. */
	bool IsThrowingForServer() const;
	/** 0..1 through the owner's current throw; 0 when not throwing. */
	float GetThrowAlpha() const;

	/** Server: tell the thrower a grenade stuck to or hurt someone. */
	void ConfirmHit(bool bKilled);
	double GetLastHitConfirmTime() const { return LastHitConfirmTime; }
	bool WasLastHitKill() const { return bLastHitKill; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	bool CanThrow() const;
	void OnSimTick(const FSweepSnipeSimTick& SimTick);
	void Release();

	UFUNCTION(Server, Reliable)
	void Server_Throw();

	UFUNCTION(Client, Unreliable)
	void Client_HitConfirmed(bool bKilled);

	UFUNCTION(Client, Unreliable)
	void Client_PickedUp();

	UPROPERTY(Replicated)
	int32 Count = 0;

	// Owning client
	double ThrowStartTime = -1000.0;
	double LastHitConfirmTime = -1000.0;
	bool bLastHitKill = false;

	// Server
	double ServerThrowStartTime = -1000.0;
	double ReleaseTime = 0.0;
	bool bReleasePending = false;

	FDelegateHandle TickHandle;
};

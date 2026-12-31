// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Combat/BallisticsMath.h"
#include "Combat/ShotSimulation.h"
#include "Replay/MatchReplay.h"
#include "Weapons/GunComponent.h"
#include "SniperRifleComponent.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FOnHitConfirmed, const FConfirmedHit&);
DECLARE_MULTICAST_DELEGATE(FOnActionCycled);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnServerShot, int32 /*ShotId*/);

/**
 * The sniper rifle: hitscan that sweeps, then a projectile, with spread and recoil.
 *
 * The client draws a shot at once (muzzle flash, tracer) and sends both tick views to the server, which re-runs the shot
 * with targets rewound to what the client saw and decides every hit. Hit markers and blood wait for the server.
 */
UCLASS(ClassGroup = (SweepSnipe), meta = (BlueprintSpawnableComponent))
class SWEEPSNIPE_API USniperRifleComponent : public UGunComponent
{
	GENERATED_BODY()

public:
	virtual FGunStats GetStats() const override;

	bool WasLastHitHeadshot() const { return bLastHitHeadshot; }

	/** Server: bring ammo back to spawn values. */
	void ResetAmmo();

	/** Server: the simulation reports what an authoritative bullet did since the last call. */
	void HandleAuthoritativeShotProgress(int32 ShotId, const SweepSnipe::Ballistics::FShotRecord& Record, const SweepSnipe::Ballistics::FBulletState& Bullet,
		int32 FirstPathPoint, int32 FirstEvent, TConstArrayView<SweepSnipe::Ballistics::FSectionCapsule> Capsules);

	/** Server: a shot's first tick is done, with everyone's sections as they were judged. For the replay, if there is one. */
	void RecordShot(const SweepSnipe::Ballistics::FSweepSurface& Surface, const SweepSnipe::Ballistics::FShotRecord& Record,
		TConstArrayView<SweepSnipe::Ballistics::FSectionCapsule> Capsules, double RewindSeconds);
	/** In a replay: the last one. */
	const FRecordedShot& GetRecordedShot() const { return RecordedShot; }
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	FOnHitConfirmed OnHitConfirmed;
	/** A shot, as it's fired, on every client that sees it. */
	FSimpleMulticastDelegate OnShotShown;
	/** The bolt opened after a shot, on every client that saw it: time for the spent casing to come out. */
	FOnActionCycled OnActionCycled;
	/** Server: a shot was accepted. Before it's simulated, so before anything it does. */
	FOnServerShot OnShotAccepted;
	/** Server: a shot hit someone. Again for each tick in which it does, and after the damage, which may have ended the match. */
	FOnServerShot OnShotHit;

protected:
	virtual void BeginPlay() override;
	virtual void FireLocal(int64 TickIndex) override;

private:
	float SpreadDegrees(bool bScoped) const;

	/** The swept surface for a request, with the shot's spread applied to both tick aims. */
	SweepSnipe::Ballistics::FSweepSurface BuildSurface(const FShotRequest& Request, bool bScoped) const;

	/** Clients: cycle the bolt a moment after a shot. */
	void StartActionCycle();

	UFUNCTION(Server, Reliable)
	void Server_Fire(const FShotRequest& Request);

	UFUNCTION(Client, Reliable)
	void Client_ShotResult(const FShotResult& Result);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_ShotCosmetic(const FShotCosmetic& Cosmetic);

	UFUNCTION()
	void OnRep_RecordedShot();

	/** The last shot, as the server judged it. Only replays get it. */
	UPROPERTY(ReplicatedUsing = OnRep_RecordedShot)
	FRecordedShot RecordedShot;

	/** The report for this rifle's next shot, stepping through FireSounds. Each machine keeps its own place. */
	FSoftObjectPath NextFireSound();

	int32 FireSoundIndex = 0;

	/** Place in CycleSounds. */
	int32 CycleSoundIndex = 0;

	bool bLastHitHeadshot = false;
};

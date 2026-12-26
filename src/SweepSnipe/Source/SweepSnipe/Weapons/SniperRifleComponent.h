// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/BallisticsMath.h"
#include "Combat/ShotSimulation.h"
#include "Weapons/ShotTypes.h"
#include "SniperRifleComponent.generated.h"

class UAudioComponent;
class UGrenadeComponent;
class UMeleeComponent;
struct FSweepSnipeSimTick;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnHitConfirmed, const FConfirmedHit&);
DECLARE_MULTICAST_DELEGATE(FOnShotFired);
DECLARE_MULTICAST_DELEGATE(FOnActionCycled);
DECLARE_MULTICAST_DELEGATE(FOnReloadStarted);
DECLARE_MULTICAST_DELEGATE(FOnReloadInterrupted);

/**
 * The sniper rifle: semi-automatic, magazine and reserve, zoom, spread and recoil.
 *
 * The owning client samples its view once per simulation tick. A trigger press fires on the next tick: the client
 * draws the shot at once (muzzle flash, tracer) and sends both tick views to the server, which re-runs the shot with
 * targets rewound to what the client saw and decides every hit. Hit markers and blood wait for the server.
 */
UCLASS(ClassGroup = (SweepSnipe), meta = (BlueprintSpawnableComponent))
class SWEEPSNIPE_API USniperRifleComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	USniperRifleComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// ---- Input (owning client) ----
	void PressTrigger();
	void RequestReload();
	void CycleZoom();
	/** On any machine: give up on a reload for a melee attack. Its rounds stay in reserve. */
	void InterruptReload();
	/** Back to unscoped, if scoped. */
	void LeaveScope();

	// ---- State ----
	int32 GetMagazineAmmo() const { return MagazineAmmo; }
	int32 GetReserveAmmo() const { return ReserveAmmo; }
	bool IsReloading() const { return bReloading || bReloadRequested; }
	/** 0 = unscoped, then one per zoom level. */
	int32 GetZoomIndex() const { return ZoomIndex; }
	bool IsScoped() const { return ZoomIndex > 0; }
	float GetMagnification() const;
	/** Horizontal FOV for the current zoom. */
	float GetFieldOfView() const;
	/** Seconds since the server last confirmed a hit for this shooter, and whether it killed. */
	double GetLastHitConfirmTime() const { return LastHitConfirmTime; }
	bool WasLastHitKill() const { return bLastHitKill; }
	bool WasLastHitHeadshot() const { return bLastHitHeadshot; }

	/** Whoever controls it: a trigger press now would fire on the next tick. */
	bool IsReadyToFire() const;
	/** Server: world time of the last shot, whoever fired it; negative before the first. */
	double GetLastServerFireTime() const { return LastServerFireTime; }

	/** Server: bring ammo back to spawn values. */
	void ResetAmmo();

	/** Server: the simulation reports what an authoritative bullet did since the last call. */
	void HandleAuthoritativeShotProgress(int32 ShotId, const SweepSnipe::Ballistics::FShotRecord& Record, const SweepSnipe::Ballistics::FBulletState& Bullet,
		int32 FirstPathPoint, int32 FirstEvent, TConstArrayView<SweepSnipe::Ballistics::FSectionCapsule> Capsules);

	FOnHitConfirmed OnHitConfirmed;
	FOnShotFired OnShotFired;
	/** The bolt opened after a shot, on every client that saw it: time for the spent casing to come out. */
	FOnActionCycled OnActionCycled;
	/** A reload begins, on every machine. The owner doesn't wait for the server. */
	FOnReloadStarted OnReloadStarted;
	FOnReloadInterrupted OnReloadInterrupted;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FViewSample
	{
		FVector Origin = FVector::ZeroVector;
		FQuat Rotation = FQuat::Identity;
		bool bValid = false;
	};

	void OnFrame();
	void OnSimTick(const FSweepSnipeSimTick& SimTick);

	/** By this machine: its human, or on the server a bot. */
	bool IsLocallyControlled() const;
	/** A cue only the human holding it hears. */
	void PlayOwnSound(const FSoftObjectPath& Sound) const;
	/** With a grenade or a melee attack. */
	bool AreHandsBusy() const;
	bool AreHandsBusyForServer() const;
	FViewSample CaptureView() const;
	bool CanFireOnTick(int64 TickIndex) const;
	void FireLocal(int64 TickIndex);
	float SpreadDegrees(bool bScoped) const;

	/** The swept surface for a request, with the shot's spread applied to both tick aims. */
	SweepSnipe::Ballistics::FSweepSurface BuildSurface(const FShotRequest& Request, bool bScoped) const;

	/** Clients: cycle the bolt a moment after a shot. */
	void StartActionCycle();

	void ServerFinishReload();

	UFUNCTION()
	void OnRep_Reloading();

	UFUNCTION(Server, Reliable)
	void Server_Fire(const FShotRequest& Request);

	UFUNCTION(Server, Reliable)
	void Server_Reload();

	UFUNCTION(Server, Reliable)
	void Server_SetZoom(uint8 InZoomIndex);

	UFUNCTION(Client, Reliable)
	void Client_ShotResult(const FShotResult& Result);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_ShotCosmetic(const FShotCosmetic& Cosmetic);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_Blood(const TArray<FVector_NetQuantize>& Locations);

	/** The owner's grenades, if they have any: throwing one keeps the hands off the rifle. */
	UPROPERTY(Transient)
	TObjectPtr<UGrenadeComponent> Grenades;

	/** The same for melee attacks. */
	UPROPERTY(Transient)
	TObjectPtr<UMeleeComponent> Melee;

	/** The owner's reload, as they hear it. */
	TWeakObjectPtr<UAudioComponent> OwnReloadAudio;

	UPROPERTY(Replicated)
	int32 MagazineAmmo = 0;

	UPROPERTY(Replicated)
	int32 ReserveAmmo = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Reloading)
	bool bReloading = false;

	UPROPERTY(Replicated)
	uint8 ZoomIndex = 0;

	/** The report for this rifle's next shot, stepping through FireSounds. Each machine keeps its own place. */
	FSoftObjectPath NextFireSound();

	int32 FireSoundIndex = 0;

	// Owning client
	FViewSample LastFrameView;
	FViewSample ThisFrameView;
	FViewSample PrevTickView;
	FViewSample CurTickView;
	int64 TriggerQueuedTick = INDEX_NONE;
	int64 LastFireTick = TNumericLimits<int64>::Min() / 2;
	int32 NextShotId = 1;
	bool bReloadRequested = false;
	double ReloadRequestTime = 0.0;
	double LastHitConfirmTime = -1000.0;
	bool bLastHitKill = false;
	bool bLastHitHeadshot = false;

	// Server
	int32 LastServerShotId = 0;
	double LastServerFireTime = -1000.0;
	double ReloadEndTime = 0.0;

	FDelegateHandle FrameHandle;
	FDelegateHandle TickHandle;
};

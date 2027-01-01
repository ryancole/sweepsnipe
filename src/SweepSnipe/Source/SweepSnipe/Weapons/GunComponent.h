// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Weapons/ShotTypes.h"
#include "GunComponent.generated.h"

class UAudioComponent;
class UGrenadeComponent;
class UMeleeComponent;
class UWeaponSlotsComponent;
struct FSweepSnipeSimTick;

DECLARE_MULTICAST_DELEGATE(FOnShotFired);
DECLARE_MULTICAST_DELEGATE(FOnReloadStarted);
DECLARE_MULTICAST_DELEGATE(FOnReloadInterrupted);

/** What makes one gun handle differently from another. */
struct FGunStats
{
	int32 MagazineSize = 1;
	float FireIntervalSeconds = 0.f;
	float ReloadSeconds = 0.f;
	/** Magnifications, cycled by the zoom input after unscoped. */
	TConstArrayView<float> ZoomLevels;
	FSoftObjectPath ReloadSound;
};

/**
 * What the guns share: magazine and reserve, reloading, zoom, and a semi-automatic trigger handled on the weapon
 * simulation's ticks.
 *
 * The owning client samples its view once per simulation tick. A trigger press fires on the next tick, through the
 * gun's own FireLocal. Only the gun in the hands (see UWeaponSlotsComponent) can be used.
 */
UCLASS(Abstract)
class SWEEPSNIPE_API UGunComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGunComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual FGunStats GetStats() const { return FGunStats(); }

	// ---- Input (owning client) ----
	void PressTrigger();
	void RequestReload();
	void CycleZoom();
	/** On any machine: give up on a reload, for a melee attack or another weapon. Its rounds stay in reserve. */
	void InterruptReload();
	/** Back to unscoped, if scoped. */
	void LeaveScope();

	// ---- State ----
	int32 GetMagazineAmmo() const { return MagazineAmmo; }
	int32 GetReserveAmmo() const { return ReserveAmmo; }
	bool IsReloading() const { return bReloading || bReloadRequested; }
	/** Seconds into the replay, for a reload under way in one; negative in a match, and in replays from before this was recorded. */
	float GetReloadRecordedTime() const { return bReloading ? ReloadRecordedTime : -1.f; }
	/** 0 = unscoped, then one per zoom level. */
	int32 GetZoomIndex() const { return ZoomIndex; }
	bool IsScoped() const { return ZoomIndex > 0; }
	float GetMagnification() const;
	/** Horizontal FOV for the current zoom. */
	float GetFieldOfView() const;
	/** Seconds since the server last confirmed a hit for this shooter, and whether it killed. */
	double GetLastHitConfirmTime() const { return LastHitConfirmTime; }
	bool WasLastHitKill() const { return bLastHitKill; }

	/** Whoever controls it: a trigger press now would fire on the next tick. */
	bool IsReadyToFire() const;
	/** Server: world time of the last shot, whoever fired it; negative before the first. */
	double GetLastServerFireTime() const { return LastServerFireTime; }

	/** On whoever fires, as they do. */
	FOnShotFired OnShotFired;
	/** A reload begins, on every machine. The owner doesn't wait for the server. */
	FOnReloadStarted OnReloadStarted;
	FOnReloadInterrupted OnReloadInterrupted;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	struct FViewSample
	{
		FVector Origin = FVector::ZeroVector;
		FQuat Rotation = FQuat::Identity;
		bool bValid = false;
	};

	/** Owning client: fire on this tick. BeginShot first. */
	virtual void FireLocal(int64 TickIndex) PURE_VIRTUAL(UGunComponent::FireLocal, );
	virtual void OnSimTick(const FSweepSnipeSimTick& SimTick);

	/** Owning client: take the round, and describe the shot for the server. */
	FShotRequest BeginShot(int64 TickIndex);
	/** Owning client: recoil, up. */
	void KickView(float Degrees);

	/** Server: whether a shot a client asks for is one it could fire now. If so, the round is taken. */
	bool AcceptShot(const FShotRequest& Request);

	/** By this machine: its human, or on the server a bot. */
	bool IsLocallyControlled() const;
	/** A cue only the human holding it hears. */
	void PlayOwnSound(const FSoftObjectPath& Sound) const;
	/** With a grenade, a melee attack or changing weapons. */
	bool AreHandsBusy() const;
	bool AreHandsBusyForServer() const;
	bool IsHeld() const;

	UPROPERTY(Transient)
	TObjectPtr<UWeaponSlotsComponent> Slots;

	UPROPERTY(Replicated)
	int32 MagazineAmmo = 0;

	UPROPERTY(Replicated)
	int32 ReserveAmmo = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Reloading)
	bool bReloading = false;

	/** When the last one began, in the recording. Only replays get it, for a jump into the middle of one. */
	UPROPERTY(Replicated)
	float ReloadRecordedTime = -1.f;

	UPROPERTY(Replicated)
	uint8 ZoomIndex = 0;

	double LastHitConfirmTime = -1000.0;
	bool bLastHitKill = false;

	// Server
	double LastServerFireTime = -1000.0;

private:
	void OnFrame();
	FViewSample CaptureView() const;
	bool CanFireOnTick(int64 TickIndex) const;
	void ServerFinishReload();

	UFUNCTION()
	void OnRep_Reloading();

	UFUNCTION(Server, Reliable)
	void Server_Reload();

	UFUNCTION(Server, Reliable)
	void Server_SetZoom(uint8 InZoomIndex);

	/** The owner's grenades, if they have any: throwing one keeps the hands off the gun. */
	UPROPERTY(Transient)
	TObjectPtr<UGrenadeComponent> Grenades;

	/** The same for melee attacks. */
	UPROPERTY(Transient)
	TObjectPtr<UMeleeComponent> Melee;

	/** The owner's reload, as they hear it. */
	TWeakObjectPtr<UAudioComponent> OwnReloadAudio;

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

	// Server
	int32 LastServerShotId = 0;
	double ReloadEndTime = 0.0;

	FDelegateHandle FrameHandle;
	FDelegateHandle TickHandle;
};

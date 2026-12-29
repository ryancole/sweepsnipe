// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Combat/ShotSimulation.h"
#include "SweepSnipeSimSubsystem.generated.h"

class APawn;
class UDamageSectionsComponent;
class USniperRifleComponent;

/** One fixed simulation tick. */
struct FSweepSnipeSimTick
{
	int64 Index = 0;
	/** World time of this tick. */
	double Time = 0.0;
	/** Seconds per tick. */
	float DeltaSeconds = 0.f;
	/** Where this tick falls within the rendered frame that produced it: 0 = last frame, 1 = this frame. */
	float FrameAlpha = 1.f;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnSweepSnipeSimTick, const FSweepSnipeSimTick&);
DECLARE_MULTICAST_DELEGATE(FOnSweepSnipeFrame);

/**
 * The fixed-rate weapon simulation (30 Hz by default), independent of frame rate.
 *
 * - Steps once per tick and tells listeners (rifles sample aim and fire on ticks).
 * - Keeps the list of shootable targets and, on the server, a short history of their damage sections for rewinding.
 * - Runs bullets in projectile flight: authoritative ones on the server, cosmetic ones (tracers) on clients.
 */
UCLASS()
class SWEEPSNIPE_API USweepSnipeSimSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Called each rendered frame before that frame's simulation ticks. */
	FOnSweepSnipeFrame OnFrame;
	FOnSweepSnipeSimTick OnSimTick;

	float GetTickSeconds() const;
	int64 GetTickIndex() const { return TickIndex; }

	void RegisterTarget(UDamageSectionsComponent* Target);
	void UnregisterTarget(UDamageSectionsComponent* Target);
	UDamageSectionsComponent* GetTarget(int32 TargetIndex) const;

	/**
	 * Damage sections of every hittable target except IgnoreActor's. On the server Time selects the recorded moment
	 * (rewind); a negative Time means "now".
	 */
	void GatherCapsules(double Time, const AActor* IgnoreActor, TArray<SweepSnipe::Ballistics::FSectionCapsule>& OutCapsules) const;

	/**
	 * Server: how far back to rewind targets to what an attacker saw. Its client renders others about half a round trip
	 * (plus interpolation) behind. ClientServerTime is the client's estimate of server time when it attacked, 0 for none.
	 */
	double GetRewindSeconds(const APawn& Attacker, double ClientServerTime) const;

	/**
	 * Server: resolve a shot's firing tick with targets rewound by RewindSeconds, then keep flying it as a projectile.
	 * The rifle is told about every event as it happens.
	 */
	void FireAuthoritativeShot(USniperRifleComponent* Rifle, int32 ShotId, const SweepSnipe::Ballistics::FSweepSurface& Surface, double RewindSeconds);

	/** Client: fly a bullet for looks only (tracer). Hits nothing, damages nothing. */
	void FireCosmeticShot(AActor* Shooter, const SweepSnipe::Ballistics::FSweepSurface& Surface, bool bLocalPrediction);

	/** Client: continue a bullet another client fired, from where the server says its hitscan segment ended. */
	void ContinueCosmeticShot(AActor* Shooter, const SweepSnipe::Ballistics::FBulletState& Bullet);

	/** Draw a shot record in the debug view (ss.Debug.Shots). */
	static void DebugDrawRecord(UWorld* World, const SweepSnipe::Ballistics::FShotRecord& Record, int32 FirstPathPoint, int32 FirstEvent, const FColor& PathColor, TConstArrayView<SweepSnipe::Ballistics::FSectionCapsule> Capsules);
	static void DebugDrawSweep(UWorld* World, const SweepSnipe::Ballistics::FSweepSurface& Surface, const FColor& Color);
	static bool IsShotDebugEnabled();

private:
	struct FActiveBullet
	{
		SweepSnipe::Ballistics::FBulletState Bullet;
		SweepSnipe::Ballistics::FShotRecord Record;
		TWeakObjectPtr<AActor> Shooter;
		TWeakObjectPtr<USniperRifleComponent> Rifle;
		int32 ShotId = 0;
		double RewindSeconds = 0.0;
		bool bAuthoritative = false;
		/** Fired without looking through the scope. */
		bool bNoScope = false;
		bool bLocalPrediction = false;
	};

	void StepSimulation(const FSweepSnipeSimTick& SimTick);
	void StepBullet(FActiveBullet& Active, const FSweepSnipeSimTick& SimTick);
	void SpawnTracerSegments(const SweepSnipe::Ballistics::FShotRecord& Record, int32 FirstPathPoint, int32 FirstEvent, bool bShowImpacts, bool bFromMuzzle, const AActor* Shooter);
	bool IsServer() const;

	TArray<TWeakObjectPtr<UDamageSectionsComponent>> Targets;
	TArray<FActiveBullet> Bullets;

	double Accumulator = 0.0;
	double LastFrameTime = 0.0;
	int64 TickIndex = 0;
	bool bStarted = false;
};

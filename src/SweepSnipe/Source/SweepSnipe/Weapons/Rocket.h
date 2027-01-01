// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Combat/BallisticsMath.h"
#include "Combat/RocketMath.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Actor.h"
#include "Rocket.generated.h"

class UAudioComponent;
class UPlasmaSmokeComponent;
class UPointLightComponent;
class UStaticMeshComponent;
struct FSweepSnipeSimTick;

/** What the server says about a rocket. Sent when something happens to it, not every tick: clients fly it in between. */
USTRUCT()
struct FRocketNetState
{
	GENERATED_BODY()

	UPROPERTY()
	FVector_NetQuantize10 Position;

	UPROPERTY()
	FVector_NetQuantize10 Velocity;

	UPROPERTY()
	bool bTumbling = false;

	UPROPERTY()
	bool bExploded = false;
};

/**
 * A rocket in flight: unguided, slow enough to see and dodge, and exploding on whatever it touches. A bullet that hits it
 * sets it off, and an explosion nearby knocks it off course.
 *
 * It steps on the fixed weapon simulation, like the sticky grenade: the server decides everything that happens to it, and
 * clients run the same steps between its updates.
 */
UCLASS(NotPlaceable, Transient)
class SWEEPSNIPE_API ARocket : public AActor
{
	GENERATED_BODY()

public:
	ARocket();

	/** Server: launch one from the shooter's eye. */
	static ARocket* Launch(UWorld& World, APawn* Shooter, const FVector& Eye, const FVector& Direction);

	/** Server: remove every rocket without exploding it, such as between matches. */
	static void RemoveAll(UWorld& World);

	/** Server: an explosion at Center knocks the rockets within Radius off course. */
	static void KnockAll(UWorld& World, const FVector& Center, float Radius);

	/**
	 * Server: a bullet's way through the world, from a shooter who saw things RewindSeconds ago, sets off the rockets on it.
	 * With Sweep, that covers Path's first stretch. The bullet carries on.
	 */
	static void ShootDownAlong(UWorld& World, TConstArrayView<FVector> Path, const SweepSnipe::Ballistics::FSweepSurface* Sweep, double RewindSeconds);

	bool HasExploded() const { return State.bExploded; }
	bool IsTumbling() const { return Body.bTumbling; }
	/** Where the simulation has it, as opposed to where it's drawn. */
	const FVector& GetSimPosition() const { return Body.Position; }
	const FVector& GetSimVelocity() const { return Body.Velocity; }

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void OnSimTick(const FSweepSnipeSimTick& SimTick);
	void Explode();
	/** Server: send the current state, and react to it here too. */
	void Publish();
	/** Where it was, for hitting it as a shooter saw it. */
	SweepSnipe::Ballistics::FSectionCapsule GetCapsule(double Time) const;

	UFUNCTION()
	void OnRep_State();
	/** Show a new state from the server. */
	void HandleState();
	/** Let out the smoke due since last frame, along the way it came. */
	void EmitTrail(const FVector& From, const FVector& To);

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UPlasmaSmokeComponent> Smoke;

	/** The motor's light. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UPointLightComponent> Glow;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> FlightAudio;
	/** The player's setting when that started: it can't change to or from binaural as it plays. */
	bool bFlightBinaural = false;

	UPROPERTY(ReplicatedUsing = OnRep_State)
	FRocketNetState State;

	SweepSnipe::Rockets::FRocketBody Body;
	FVector PrevPosition = FVector::ZeroVector;
	double LastSimTime = 0.0;

	/** Difference between where it's drawn and where it is, eased out: at first it leaves the tube, not the eye. */
	FVector VisualError = FVector::ZeroVector;
	FVector DrawnPosition = FVector::ZeroVector;
	bool bDrawn = false;
	bool bShownExploded = false;
	/** Distance flown since the last puff of smoke. */
	float SinceLastPuff = 0.f;

	/** Client: ticks spent waiting against something for the server to say it exploded. */
	int32 TicksHeld = 0;

	// Server
	/** Kept separately from the instigator pawn, which may be dead and gone when it explodes. */
	TWeakObjectPtr<AController> ShooterController;

	struct FPastPosition
	{
		double Time = 0.0;
		FVector Position = FVector::ZeroVector;
	};
	/** Oldest first, for as long as shots are rewound. */
	TArray<FPastPosition> History;

	FDelegateHandle TickHandle;
};

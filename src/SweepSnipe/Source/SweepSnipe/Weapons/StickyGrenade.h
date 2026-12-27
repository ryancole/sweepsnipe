// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Combat/GrenadeMath.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Actor.h"
#include "StickyGrenade.generated.h"

class UAudioComponent;
class UDamageSectionsComponent;
class UMaterialInstanceDynamic;
class UPlasmaSmokeComponent;
class UPointLightComponent;
class UStaticMeshComponent;
struct FSweepSnipeSimTick;

UENUM()
enum class EGrenadePhase : uint8
{
	Flying,
	Stuck,
	/** Stopped on the ground. */
	Resting,
	Exploded,
};

/** What the server says about a grenade. Sent when something happens to it, not every tick: clients fly it in between. */
USTRUCT()
struct FGrenadeNetState
{
	GENERATED_BODY()

	UPROPERTY()
	EGrenadePhase Phase = EGrenadePhase::Flying;

	UPROPERTY()
	bool bFuseLit = false;

	UPROPERTY()
	FVector_NetQuantize10 Position;

	UPROPERTY()
	FVector_NetQuantize10 Velocity;

	/** While stuck: who to, which of their damage sections, and where in that section's space. */
	UPROPERTY()
	TObjectPtr<AActor> Target;

	UPROPERTY()
	uint8 SectionIndex = 0;

	UPROPERTY()
	FVector_NetQuantize10 Offset;
};

/**
 * A thrown sticky grenade. It sticks to anything with damage sections (players and dummies) that it hits, or that steps
 * on it once it has landed, and bounces off everything else; once it sticks or comes to rest its fuse burns, then it explodes.
 *
 * It steps on the fixed weapon simulation. The server decides every bounce, stick and explosion; clients run the same
 * steps between its updates so it moves smoothly, but never decide anything themselves.
 */
UCLASS(NotPlaceable, Transient)
class SWEEPSNIPE_API AStickyGrenade : public AActor
{
	GENERATED_BODY()

public:
	AStickyGrenade();

	/** Server: launch a grenade thrown by Thrower. */
	static AStickyGrenade* Throw(UWorld& World, APawn* Thrower, const FVector& Position, const FVector& Velocity);

	/** Server: remove every grenade without exploding it, such as between matches. */
	static void RemoveAll(UWorld& World);

	/** Server: whether an explosion's smoke hides one point from another, for bots, who can't see it. */
	static bool IsSmokeBetween(const UWorld& World, const FVector& From, const FVector& To);

	/** For the mesh to be the size grenades are. */
	static float GetMeshScale();

	/** First world geometry a grenade-sized ball meets on From -> To. */
	static bool SweepWorld(const UWorld& World, const FVector& From, const FVector& To, SweepSnipe::Ballistics::FWorldHit& OutHit);

	EGrenadePhase GetPhase() const { return State.Phase; }
	/** Who it's stuck to, if anyone. */
	AActor* GetStuckTarget() const { return State.Phase == EGrenadePhase::Stuck ? State.Target.Get() : nullptr; }
	/** Where the simulation has it, as opposed to where it's drawn. */
	const FVector& GetSimPosition() const { return Body.Position; }

	/** Whether a line passes through it, and where. */
	bool IsOnLine(const FVector& From, const FVector& To, FVector& OutAt) const;
	const FVector& GetMiddle() const { return Body.Position; }
	/** Server: knocked by a shot, an explosion or a blow (kg cm/s), unless it's stuck to someone. A burning fuse burns on. */
	void Push(const FVector& Impulse, const FVector& At);

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void OnSimTick(const FSweepSnipeSimTick& SimTick);
	void StepFlight(const FSweepSnipeSimTick& SimTick);
	void Stick(const SweepSnipe::Ballistics::FSectionCapsule& Capsule);
	/** Server: on the ground, stick to anyone who steps on it, its thrower included. */
	void StickToWhoeverTouches();
	/** The stuck target died or left: fall off. */
	void Release();
	void Explode();
	void DamageTargets();

	/** Server: send the current state, and react to it here too. */
	void Publish(EGrenadePhase Phase);

	UFUNCTION()
	void OnRep_State();
	/** Show a new state from the server: sounds, fuse, explosion. */
	void HandleState();

	bool ResolveStuckPosition(FVector& OutPosition) const;
	bool IsLocalPlayer(const AActor* Actor) const;
	/** Let out the wisps due since last frame, along the way it came. */
	void EmitWisps(const FVector& From, const FVector& To, float DeltaSeconds);

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** Wisps coming off it. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UPlasmaSmokeComponent> Smoke;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UPointLightComponent> Glow;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CoreMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> FuseAudio;

	UPROPERTY(ReplicatedUsing = OnRep_State)
	FGrenadeNetState State;

	SweepSnipe::Grenades::FGrenadeBody Body;
	FVector PrevPosition = FVector::ZeroVector;
	double LastSimTime = 0.0;

	/** Difference between where it was drawn and where the server put it, eased out. */
	FVector VisualError = FVector::ZeroVector;
	FVector DrawnPosition = FVector::ZeroVector;
	bool bDrawn = false;
	EGrenadePhase ShownPhase = EGrenadePhase::Flying;
	double FuseLitTime = -1.0;
	/** Fraction of a wisp still owed. */
	float WispsDue = 0.f;

	/** Client: ticks spent waiting against a player for the server to say it stuck. */
	int32 TicksHeld = 0;

	// Server
	/** Kept separately from the instigator pawn, which may be dead and gone when it explodes. */
	TWeakObjectPtr<AController> ThrowerController;
	TWeakObjectPtr<UDamageSectionsComponent> StuckSections;
	double ThrowTime = -1.0;
	double ExplodeTime = -1.0;

	FDelegateHandle TickHandle;
};

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShotEffects.generated.h"

class UPointLightComponent;
enum class ESurface : uint8;

/** The light of a flash, which fades out. Client-only. */
UCLASS(NotPlaceable, Transient)
class SWEEPSNIPE_API AShotEffectActor : public AActor
{
	GENERATED_BODY()

public:
	AShotEffectActor();

	void Setup(const FLinearColor& Color, float InLifetime, float LightIntensity, float LightRadius = 600.f);

	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Light;

	float Lifetime = 0.1f;
	float Age = 0.f;
	float StartLightIntensity = 0.f;
};

/** Shot effects. Each does nothing on a dedicated server. */
namespace ShotEffects
{
	/**
	 * Where a bullet visibly leaves the shooter's rifle: the end of its barrel, as whoever is watching sees it. The bullet really
	 * goes from the eye, at Start, and first meets something or turns at End; up against that, the place is pulled back
	 * toward the eye. With no rifle in view, as through the scope, it's beside and below the eye.
	 */
	SWEEPSNIPE_API FVector MuzzleLocation(const AActor* Shooter, const FVector& Start, const FVector& End);

	/**
	 * A smoke trail along a bullet's path, ricochets included: a ribbon that grows at the bullet's speed, holds, then bends and fades (see ShotTrail.h).
	 * With a Muzzle, Path[0] is the shooter's eye and the trail starts at the muzzle instead. Without one, the path is a tick
	 * of a projectile's flight, past the hitscan range.
	 */
	SWEEPSNIPE_API void SpawnTrail(UWorld* World, TConstArrayView<FVector> Path, const TOptional<FVector>& Muzzle = {});
	/** Sparks and dust where a bullet hits or bounces off the world, and the mark it leaves there (see BulletMark.h). */
	SWEEPSNIPE_API void SpawnWorldImpact(UWorld* World, const FVector& Location, const FVector& Normal, ESurface Surface);
	SWEEPSNIPE_API void SpawnMuzzleFlash(UWorld* World, const FVector& Location, const FVector& Direction);

	/** A flash and a cloud of glowing smoke that fills about Radius, then thins out over Seconds. */
	SWEEPSNIPE_API void SpawnExplosion(UWorld* World, const FVector& Location, float Radius, float Seconds, const FLinearColor& Color);

	/** Smoke out of the back of a rocket launcher whose muzzle is at Location, as it fires along Direction. */
	SWEEPSNIPE_API void SpawnBackblast(UWorld* World, const FVector& Location, const FVector& Direction);
}

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ParticleEffects.generated.h"

class AActor;
enum class ESurface : uint8;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;

/**
 * Plays the Niagara effects that scripts/editor/create_effects.py makes: see etc/design/effects.md. It loads them with the level,
 * so that none has to be as it's first seen, and starts those a map has all the time. Not created on a dedicated server.
 */
UCLASS()
class SWEEPSNIPE_API UParticleEffectsSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/** Plays once at Location or, with Follow, where that is from it as it moves. A Parameter is the effect's User.<name>. Null if nothing plays. */
	UNiagaraComponent* Play(const FSoftObjectPath& Effect, const FVector& Location, FName Parameter = NAME_None, const FVector& Value = FVector::ZeroVector, USceneComponent* Follow = nullptr);

	/** After a jump in a replay: what was in the air is from another moment. */
	void Clear();

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraSystem>> Systems;

	/** What bullets leave (BulletMark.h). Loaded with the level too: run through the editor's binary, the first of each would else be a grey square. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInterface>> Marks;

	TArray<TWeakObjectPtr<UNiagaraComponent>> Playing;
};

/** Each does nothing on a dedicated server, or on the way to another moment of a replay. */
namespace ParticleEffects
{
	/** Where a bullet hit the world or bounced off it. */
	SWEEPSNIPE_API void PlayImpact(const UWorld* World, const FVector& Location, const FVector& Normal, ESurface Surface);

	/** A shield taking a hit at Location, or with bBreaks bursting. Not for whoever looks out through it: it would be in their eyes. */
	SWEEPSNIPE_API void PlayShield(const AActor& Who, const FVector& Location, bool bBreaks);

	/** A vent throwing someone this way. */
	SWEEPSNIPE_API void PlayVent(const UWorld* World, const FVector& Location, const FVector& Direction);

	/** Where a shield round someone standing at Center is hit, and which way is out there. Location can be off the body, as an explosion's is. */
	SWEEPSNIPE_API FVector FindShield(const FVector& Center, const FVector& Location, FVector& OutNormal);
}

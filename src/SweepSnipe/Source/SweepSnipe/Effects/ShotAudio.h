// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Combat/CombatCues.h"
#include "Subsystems/WorldSubsystem.h"
#include "ShotAudio.generated.h"

class AActor;
enum class ESurface : uint8;
class UAudioComponent;
class USceneComponent;
class USoundAttenuation;
class USoundBase;
class UWorld;

/**
 * Loads and primes every combat sound when a game world starts, and keeps them loaded, so the first shot isn't
 * silent or late while its sound loads. Not created on a dedicated server.
 */
UCLASS()
class SWEEPSNIPE_API UShotAudioSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/** How the sound fades, but never binaural. Null if it doesn't. */
	USoundAttenuation* GetPanned(const USoundBase& Sound);

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> Sounds;

	/** By the sounds' own attenuation. */
	UPROPERTY(Transient)
	TMap<TObjectPtr<const USoundAttenuation>, TObjectPtr<USoundAttenuation>> Panned;
};

/**
 * Combat audio cues. Sounds come from the Audio section of USweepSnipeSettings. Each function does nothing on a
 * dedicated server or when its sound isn't set.
 */
namespace ShotAudio
{
	/** Gets a sound's recording ready to play at once, or those a MetaSound plays. */
	SWEEPSNIPE_API void PrepareWaves(USoundBase& Sound);

	/** The next of a sound's variations, stepping through them in order. Null if there are none. */
	SWEEPSNIPE_API FSoftObjectPath NextVariation(TConstArrayView<FSoftObjectPath> Variations, int32& Place);

	/**
	 * Location, moved a little so that the engine's check for walls, a line from there to Listener, doesn't start on the
	 * surface the sound was made on: towards Listener if nothing is in between, and away from them if something is.
	 */
	SWEEPSNIPE_API FVector ClearOfSurface(const UWorld& World, const FVector& Location, const FVector& Listener);

	/** At a point in the world, with the sound's own attenuation. bOwn: made by the local player, so never binaural. */
	SWEEPSNIPE_API void PlayAt(UWorld* World, const FSoftObjectPath& Sound, const FVector& Location, float Volume = 1.f, float Pitch = 1.f, bool bOwn = false);

	/** Moving with a component, or one of its bones. Null if nothing played. */
	SWEEPSNIPE_API UAudioComponent* PlayAttached(const FSoftObjectPath& Sound, USceneComponent* Component, FName Bone = NAME_None);

	/** Like Play2D, for a sound that may have to be cut short. Null if nothing played. */
	SWEEPSNIPE_API UAudioComponent* Start2D(UWorld* World, const FSoftObjectPath& Sound);

	/** Not positioned: the local player's own rifle and shield cues. */
	SWEEPSNIPE_API void Play2D(UWorld* World, const FSoftObjectPath& Sound, float Volume = 1.f);

	/** The voice of someone who just died, going where their head goes. bFell: they fell off the map. */
	SWEEPSNIPE_API void PlayDeathCry(USceneComponent* Body, FName Head, bool bFell);

	/** A bullet hitting the world, or bouncing off it. */
	SWEEPSNIPE_API void PlayImpact(UWorld* World, const FVector& Location, bool bRicochet, ESurface Surface);

	/** A hit on a player, where it happened; the shooter, if they're the local player, also hears it 2D. */
	SWEEPSNIPE_API void PlayHit(UWorld* World, SweepSnipe::EHitCue Cue, const FVector& Location, const AActor* Shooter);

	/** The crack of a bullet passing close to the local player. Not for the player who fired it. */
	SWEEPSNIPE_API void PlayNearMiss(UWorld* World, TConstArrayView<FVector> Path, const AActor* Shooter);
}

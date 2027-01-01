// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AmbienceSubsystem.generated.h"

class UAudioComponent;
class USoundBase;
struct FAmbientSource;
struct FPlayableMap;

/**
 * What a map sounds like when nobody does anything: the bed and the sources that USweepSnipeSettings::Maps gives it. It
 * plays from the countdown until the lobby, where the menu's music takes over. Each client plays its own, and nothing in
 * it depends on what players do, so it tells nobody anything. Not created on a dedicated server.
 */
UCLASS()
class SWEEPSNIPE_API UAmbienceSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	/** Null in a level without ambience, and in the main menu's, which isn't a map one plays. */
	const FPlayableMap* FindMap() const;
	/** The game's volume for it times the player's. */
	static float GetVolume();
	void Start(const FPlayableMap& Map);
	void Stop();
	/** Starts the loops that come from a place again, where they are. */
	void RestartPlaced();
	void PlayOccasional(const FAmbientSource& Source);

	/** Loaded with the level, so none has to be while playing. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> Sounds;

	/** The bed and the sources that never stop, then the last of each that comes now and then. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAudioComponent>> Playing;

	/** For each of the map's sources, seconds until it's heard next. Unused for loops. */
	TArray<float> Waits;

	bool bPlaying = false;
	/** What it was last set to. */
	float Volume = 0.f;
	/** The player's setting when the loops started: they can't change to or from binaural as they play. */
	bool bBinaural = false;
};

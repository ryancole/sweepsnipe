// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "MenuMusicSubsystem.generated.h"

class UAudioComponent;

/**
 * Plays the menu's music in the main menu and in a match's lobby, however the player got there. It belongs to the game
 * rather than a level, so it carries on through the loading screen between the two, and fades out when a match starts.
 */
UCLASS()
class SWEEPSNIPE_API UMenuMusicSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	bool Tick(float DeltaSeconds);
	/** Whether this is a place for music. Unset between levels, and until the match state has arrived: leave it as it is. */
	TOptional<bool> IsWanted() const;
	/** The game's volume for it times the player's. */
	static float GetVolume();
	void Start();
	void Stop();

	/** Kept while it fades out too, or it would be collected before it has. */
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Music;

	/** The last answer to IsWanted. */
	bool bRightPlace = false;
	bool bPlaying = false;
	/** What it was last set to. */
	float Volume = 0.f;
	FTSTicker::FDelegateHandle TickHandle;
};

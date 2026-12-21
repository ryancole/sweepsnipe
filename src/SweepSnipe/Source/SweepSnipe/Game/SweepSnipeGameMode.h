// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "SweepSnipeGameMode.generated.h"

class ASweepSnipeCharacter;

/** Shooting range rules: spawn, die, respawn. No scoring yet. Runs on the dedicated server. */
UCLASS()
class SWEEPSNIPE_API ASweepSnipeGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASweepSnipeGameMode();

	/** A player died. The range respawns them after RespawnSeconds. */
	virtual void OnPlayerKilled(ASweepSnipeCharacter* Victim, AController* Killer);
};

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "SweepSnipeMenuGameMode.generated.h"

/** The main menu level: no pawn, no HUD, just ASweepSnipeMenuPlayerController's menu over the level's camera. */
UCLASS()
class SWEEPSNIPE_API ASweepSnipeMenuGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASweepSnipeMenuGameMode();
};

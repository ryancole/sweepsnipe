// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "SweepSnipeMenuPlayerController.generated.h"

class SMainMenu;

/** Puts the main menu on screen. The view is the menu level's camera, which activates itself for player 0. */
UCLASS()
class SWEEPSNIPE_API ASweepSnipeMenuPlayerController : public APlayerController
{
	GENERATED_BODY()

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TSharedPtr<SMainMenu> Menu;
};

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "SweepSnipeMenuPlayerController.generated.h"

class SMainMenu;
class UAudioComponent;

/** Puts the main menu on screen and plays its music. The view behind it is AMenuSkirmish's. */
UCLASS()
class SWEEPSNIPE_API ASweepSnipeMenuPlayerController : public APlayerController
{
	GENERATED_BODY()

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void StartMusic();

	TSharedPtr<SMainMenu> Menu;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Music;
};

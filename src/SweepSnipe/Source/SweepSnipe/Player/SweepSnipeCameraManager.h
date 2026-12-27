// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "SweepSnipeCameraManager.generated.h"

/** Shows the map's lobby view while everyone is in the lobby, and otherwise whatever the player is looking through. */
UCLASS()
class SWEEPSNIPE_API ASweepSnipeCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

protected:
	virtual void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;

private:
	bool bShowingLobby = false;
};

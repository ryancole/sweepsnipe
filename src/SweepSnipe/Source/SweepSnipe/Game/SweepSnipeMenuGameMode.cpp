// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeMenuGameMode.h"
#include "Player/SweepSnipeMenuPlayerController.h"

ASweepSnipeMenuGameMode::ASweepSnipeMenuGameMode()
{
	DefaultPawnClass = nullptr;
	SpectatorClass = nullptr;
	HUDClass = nullptr;
	PlayerControllerClass = ASweepSnipeMenuPlayerController::StaticClass();
}

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeMenuGameMode.h"
#include "Online/CrashReports.h"
#include "Player/SweepSnipeMenuPlayerController.h"
#include "TimerManager.h"

ASweepSnipeMenuGameMode::ASweepSnipeMenuGameMode()
{
	DefaultPawnClass = nullptr;
	SpectatorClass = nullptr;
	HUDClass = nullptr;
	PlayerControllerClass = ASweepSnipeMenuPlayerController::StaticClass();
}

void ASweepSnipeMenuGameMode::StartPlay()
{
	Super::StartPlay();
	if (SweepSnipe::IsAskedToCrash(TEXT("Menu")))
	{
		// Once the menu has been on screen for a while.
		FTimerHandle Timer;
		GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateStatic(&SweepSnipe::CrashIfAskedTo, TEXT("Menu")), 3.f, false);
	}
}

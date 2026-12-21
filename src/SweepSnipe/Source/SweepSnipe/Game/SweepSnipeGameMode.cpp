// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeGameMode.h"
#include "Game/SweepSnipeGameState.h"
#include "Player/SweepSnipeCharacter.h"
#include "Player/SweepSnipePlayerController.h"
#include "Settings/SweepSnipeSettings.h"
#include "TimerManager.h"
#include "UI/SweepSnipeHUD.h"

ASweepSnipeGameMode::ASweepSnipeGameMode()
{
	DefaultPawnClass = ASweepSnipeCharacter::StaticClass();
	PlayerControllerClass = ASweepSnipePlayerController::StaticClass();
	HUDClass = ASweepSnipeHUD::StaticClass();
	GameStateClass = ASweepSnipeGameState::StaticClass();
	PlayerStateClass = ASweepSnipePlayerState::StaticClass();
}

void ASweepSnipeGameMode::OnPlayerKilled(ASweepSnipeCharacter* Victim, AController* Killer)
{
	if (!Victim)
	{
		return;
	}
	TWeakObjectPtr<ASweepSnipeCharacter> WeakVictim(Victim);
	TWeakObjectPtr<AController> WeakController(Victim->GetController());
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, WeakVictim, WeakController]()
	{
		if (ASweepSnipeCharacter* Dead = WeakVictim.Get())
		{
			Dead->Destroy();
		}
		if (AController* Controller = WeakController.Get())
		{
			RestartPlayer(Controller);
		}
	}), USweepSnipeSettings::Get().RespawnSeconds, false);
}

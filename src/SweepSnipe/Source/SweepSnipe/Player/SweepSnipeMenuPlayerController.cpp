// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/SweepSnipeMenuPlayerController.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Game/MenuSkirmish.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "UI/SMainMenu.h"

void ASweepSnipeMenuPlayerController::BeginPlay()
{
	Super::BeginPlay();

	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	USweepSnipeTravelSubsystem* Travel = UGameInstance::GetSubsystem<USweepSnipeTravelSubsystem>(GetGameInstance());
	if (!IsLocalController() || !Viewport || !Travel)
	{
		return;
	}
	// The fight behind the menu. It has the camera.
	GetWorld()->SpawnActor<AMenuSkirmish>()->Start(*this);

	Menu = SNew(SMainMenu).PlayerController(this).Travel(Travel);
	Viewport->AddViewportWidgetContent(Menu.ToSharedRef(), 10);
	SetShowMouseCursor(true);
	SetInputMode(FInputModeUIOnly().SetWidgetToFocus(Menu).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
}

void ASweepSnipeMenuPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Menu.IsValid())
	{
		if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
		{
			Viewport->RemoveViewportWidgetContent(Menu.ToSharedRef());
		}
		Menu.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

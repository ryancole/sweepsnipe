// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/SweepSnipePlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "Game/SweepSnipeGameState.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Player/SweepSnipeCameraManager.h"
#include "Player/SweepSnipeInput.h"
#include "UI/SLobby.h"
#include "UI/SPauseMenu.h"

ASweepSnipePlayerController::ASweepSnipePlayerController()
{
	PlayerCameraManagerClass = ASweepSnipeCameraManager::StaticClass();
}

void ASweepSnipePlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		FocusGame();
	}
}

void ASweepSnipePlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveWidget(Menu);
	Menu.Reset();
	RemoveWidget(Lobby);
	Lobby.Reset();
	Super::EndPlay(EndPlayReason);
}

void ASweepSnipePlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent))
	{
		Input->BindAction(GetInputConfig()->Menu, ETriggerEvent::Started, this, &ASweepSnipePlayerController::OpenMenu);
		Input->BindAction(GetInputConfig()->Scores, ETriggerEvent::Started, this, &ASweepSnipePlayerController::ShowScores);
		Input->BindAction(GetInputConfig()->Scores, ETriggerEvent::Completed, this, &ASweepSnipePlayerController::HideScores);
		Input->BindAction(GetInputConfig()->Scores, ETriggerEvent::Canceled, this, &ASweepSnipePlayerController::HideScores);
	}
}

void ASweepSnipePlayerController::OpenMenu()
{
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	USweepSnipeTravelSubsystem* Travel = UGameInstance::GetSubsystem<USweepSnipeTravelSubsystem>(GetGameInstance());
	if (Menu.IsValid() || Lobby.IsValid() || !Viewport || !Travel || Travel->IsLoading())
	{
		return;
	}
	Menu = SNew(SPauseMenu)
		.Travel(Travel)
		.OnResume(FSimpleDelegate::CreateUObject(this, &ASweepSnipePlayerController::CloseMenu))
		.OnLeave(FSimpleDelegate::CreateUObject(this, &ASweepSnipePlayerController::Leave))
		.OnQuit(FSimpleDelegate::CreateUObject(this, &ASweepSnipePlayerController::Quit));
	Viewport->AddViewportWidgetContent(Menu.ToSharedRef(), 20); // Over the HUD, under the loading screen.

	FocusMenu(Menu.ToSharedRef());
	if (GetNetMode() == NM_Standalone)
	{
		SetPause(true);
	}
}

void ASweepSnipePlayerController::CloseMenu()
{
	if (!Menu.IsValid())
	{
		return;
	}
	RemoveWidget(Menu);
	Menu.Reset();
	if (GetNetMode() == NM_Standalone)
	{
		SetPause(false);
	}
	FocusGame();
}

void ASweepSnipePlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	UpdateLobby();
}

void ASweepSnipePlayerController::UpdateLobby()
{
	const ASweepSnipeGameState* State = GetWorld()->GetGameState<ASweepSnipeGameState>();
	const bool bInLobby = State && State->IsInLobby();
	if (bInLobby == Lobby.IsValid())
	{
		return;
	}
	if (!bInLobby)
	{
		RemoveWidget(Lobby);
		Lobby.Reset();
		FocusGame();
		return;
	}
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	USweepSnipeTravelSubsystem* Travel = UGameInstance::GetSubsystem<USweepSnipeTravelSubsystem>(GetGameInstance());
	if (!Viewport || !Travel)
	{
		return;
	}
	CloseMenu();
	Lobby = SNew(SLobby)
		.PlayerController(this)
		.Travel(Travel)
		.OnLeave(FSimpleDelegate::CreateUObject(this, &ASweepSnipePlayerController::Leave))
		.OnQuit(FSimpleDelegate::CreateUObject(this, &ASweepSnipePlayerController::Quit));
	Viewport->AddViewportWidgetContent(Lobby.ToSharedRef(), 20); // Where the pause menu goes.
	FocusMenu(Lobby.ToSharedRef());
}

void ASweepSnipePlayerController::Server_SetReady_Implementation(bool bReady)
{
	const ASweepSnipeGameState* State = GetWorld()->GetGameState<ASweepSnipeGameState>();
	ASweepSnipePlayerState* Mine = GetPlayerState<ASweepSnipePlayerState>();
	if (Mine && State && State->IsInLobby())
	{
		Mine->SetReady(bReady); // The game mode looks at everyone's.
	}
}

void ASweepSnipePlayerController::Leave()
{
	CloseMenu();
	UGameInstance::GetSubsystem<USweepSnipeTravelSubsystem>(GetGameInstance())->ReturnToMainMenu();
}

void ASweepSnipePlayerController::Quit()
{
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}

void ASweepSnipePlayerController::FocusMenu(const TSharedRef<SWidget>& Widget)
{
	HideScores();
	FlushPressedKeys(); // Or held keys would keep the player walking.
	SetShowMouseCursor(true);
	SetInputMode(FInputModeUIOnly().SetWidgetToFocus(Widget).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
}

void ASweepSnipePlayerController::FocusGame()
{
	// Mouse look: hide the cursor and keep it captured and locked to the game window.
	SetShowMouseCursor(false);
	SetInputMode(FInputModeGameOnly());
}

void ASweepSnipePlayerController::RemoveWidget(const TSharedPtr<SWidget>& Widget) const
{
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (Widget.IsValid() && Viewport)
	{
		Viewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
	}
}

void ASweepSnipePlayerController::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	if (PlayerCameraManager && PlayerCameraManager->GetCameraCacheTime() > 0.f)
	{
		OutResult.Location = PlayerCameraManager->GetCameraLocation();
		OutResult.Rotation = PlayerCameraManager->GetCameraRotation();
	}
}

USweepSnipeInput* ASweepSnipePlayerController::GetInputConfig() const
{
	if (!InputConfig)
	{
		InputConfig = NewObject<USweepSnipeInput>(const_cast<ASweepSnipePlayerController*>(this));
		InputConfig->Build();
	}
	return InputConfig;
}

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/SweepSnipePlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Player/SweepSnipeInput.h"
#include "UI/SPauseMenu.h"

void ASweepSnipePlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		// Mouse look: hide the cursor and keep it captured and locked to the game window.
		SetShowMouseCursor(false);
		SetInputMode(FInputModeGameOnly());
	}
}

void ASweepSnipePlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveMenuWidget();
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
	if (Menu.IsValid() || !Viewport || !Travel || Travel->IsLoading())
	{
		return;
	}
	Menu = SNew(SPauseMenu)
		.Travel(Travel)
		.OnResume(FSimpleDelegate::CreateUObject(this, &ASweepSnipePlayerController::CloseMenu))
		.OnLeave(FSimpleDelegate::CreateWeakLambda(this, [this]()
		{
			CloseMenu();
			UGameInstance::GetSubsystem<USweepSnipeTravelSubsystem>(GetGameInstance())->ReturnToMainMenu();
		}))
		.OnQuit(FSimpleDelegate::CreateWeakLambda(this, [this]()
		{
			UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
		}));
	Viewport->AddViewportWidgetContent(Menu.ToSharedRef(), 20); // Over the HUD, under the loading screen.

	HideScores();
	FlushPressedKeys(); // Or held keys would keep the player walking.
	SetShowMouseCursor(true);
	SetInputMode(FInputModeUIOnly().SetWidgetToFocus(Menu).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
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
	RemoveMenuWidget();
	if (GetNetMode() == NM_Standalone)
	{
		SetPause(false);
	}
	SetShowMouseCursor(false);
	SetInputMode(FInputModeGameOnly());
}

void ASweepSnipePlayerController::RemoveMenuWidget()
{
	if (Menu.IsValid())
	{
		if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
		{
			Viewport->RemoveViewportWidgetContent(Menu.ToSharedRef());
		}
		Menu.Reset();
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

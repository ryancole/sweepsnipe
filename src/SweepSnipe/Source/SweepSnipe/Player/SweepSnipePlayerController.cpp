// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/SweepSnipePlayerController.h"
#include "Player/SweepSnipeInput.h"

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

USweepSnipeInput* ASweepSnipePlayerController::GetInputConfig() const
{
	if (!InputConfig)
	{
		InputConfig = NewObject<USweepSnipeInput>(const_cast<ASweepSnipePlayerController*>(this));
		InputConfig->Build();
	}
	return InputConfig;
}

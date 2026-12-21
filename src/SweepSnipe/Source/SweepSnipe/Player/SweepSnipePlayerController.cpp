// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/SweepSnipePlayerController.h"
#include "Player/SweepSnipeInput.h"

USweepSnipeInput* ASweepSnipePlayerController::GetInputConfig() const
{
	if (!InputConfig)
	{
		InputConfig = NewObject<USweepSnipeInput>(const_cast<ASweepSnipePlayerController*>(this));
		InputConfig->Build();
	}
	return InputConfig;
}

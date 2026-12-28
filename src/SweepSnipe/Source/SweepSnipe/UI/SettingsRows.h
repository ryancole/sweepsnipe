// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class SMenuButton;

/** The rows of the player's own settings, for the main menu and the menus in a match alike. Each works by itself. */
namespace SweepSnipe::SettingsRows
{
	TArray<TSharedRef<SMenuButton>> Mouse();
	TArray<TSharedRef<SMenuButton>> Sound();
	TArray<TSharedRef<SMenuButton>> Graphics();

	FText MouseTitle();
	FText SoundTitle();
	FText GraphicsTitle();
}

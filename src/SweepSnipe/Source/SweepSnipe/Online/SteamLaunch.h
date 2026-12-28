// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

namespace SweepSnipe
{
	/**
	 * A Shipping game started outside Steam (from its folder, say) asks Steam to start it instead, and ends: only then does
	 * Steam know which game it is. The engine can do this too, but takes the app id from a define that an installed engine
	 * can't be built with. Ours is SteamDevAppId in DefaultEngine.ini.
	 *
	 * Does nothing with steam_appid.txt beside the game, as in the zips package.ps1 makes, with Valve's test app or -nosteam.
	 */
	void RestartInSteamIfNeeded();
}

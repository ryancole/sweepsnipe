// Copyright Epic Games, Inc. All Rights Reserved.

#include "Online/SteamLaunch.h"

#if WITH_SWEEPSNIPE_STEAM && UE_BUILD_SHIPPING

#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Modules/ModuleManager.h"

THIRD_PARTY_INCLUDES_START
#include <steam/steam_api.h>
THIRD_PARTY_INCLUDES_END

void SweepSnipe::RestartInSteamIfNeeded()
{
	constexpr int32 TestAppId = 480; // Steam would start Valve's Spacewar.
	int32 AppId = 0;
	if (!GConfig->GetInt(TEXT("OnlineSubsystemSteam"), TEXT("SteamDevAppId"), AppId, GEngineIni) || AppId <= 0 || AppId == TestAppId
		|| FParse::Param(FCommandLine::Get(), TEXT("nosteam")))
	{
		return;
	}
	// The engine's module loads Steam's DLL, which isn't beside the game.
	if (FModuleManager::Get().LoadModule(TEXT("SteamShared")) && SteamAPI_RestartAppIfNecessary(AppId))
	{
		FPlatformMisc::RequestExit(false);
	}
}

#else

void SweepSnipe::RestartInSteamIfNeeded() {}

#endif

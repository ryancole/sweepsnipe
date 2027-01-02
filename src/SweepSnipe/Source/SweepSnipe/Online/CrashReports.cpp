// Copyright Epic Games, Inc. All Rights Reserved.

#include "Online/CrashReports.h"
#include "GenericPlatform/GenericPlatformCrashContext.h"
#include "HAL/PlatformMisc.h"

#if WITH_SWEEPSNIPE_STEAM
#include "OnlineSubsystem.h"
#include "OnlineSubsystemNames.h"

THIRD_PARTY_INCLUDES_START
#include <steam/steam_api.h>
THIRD_PARTY_INCLUDES_END
#endif

namespace
{
	/** A name that's easy to find in a call stack. */
	FORCENOINLINE void CrashOnPurpose()
	{
		*reinterpret_cast<volatile int32*>(3) = 13;
	}
}

void SweepSnipe::NamePlayerInCrashReports()
{
#if WITH_SWEEPSNIPE_STEAM
	if (IOnlineSubsystem::Get(STEAM_SUBSYSTEM) && SteamUser())
	{
		FGenericCrashContext::SetGameData(TEXT("SteamId"), LexToString(SteamUser()->GetSteamID().ConvertToUint64()));
	}
#endif
}

bool SweepSnipe::IsAskedToCrash(const TCHAR* Moment)
{
	return FPlatformMisc::GetEnvironmentVariable(TEXT("SWEEPSNIPE_TEST_CRASH")) == Moment;
}

void SweepSnipe::CrashIfAskedTo(const TCHAR* Moment)
{
	if (IsAskedToCrash(Moment))
	{
		CrashOnPurpose();
	}
}

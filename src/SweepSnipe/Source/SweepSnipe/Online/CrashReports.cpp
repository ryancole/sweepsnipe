// Copyright Epic Games, Inc. All Rights Reserved.

#include "Online/CrashReports.h"
#include "GenericPlatform/GenericPlatformCrashContext.h"
#include "HAL/PlatformMisc.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"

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

void SweepSnipe::NameServerBuildInCrashReports()
{
	FGenericCrashContext::SetGameData(TEXT("ServerBuild"), FPlatformMisc::GetEnvironmentVariable(TEXT("SWEEPSNIPE_BUILD")));
}

void SweepSnipe::OnlyReportWhenAsked()
{
#if !WITH_EDITOR
	if (FApp::IsUnattended())
	{
		return;
	}
	// The engine reads this from the editor's settings also in a game, which has none, and takes a missing one for a yes.
	if (GEditorSettingsIni.IsEmpty())
	{
		GEditorSettingsIni = TEXT("EditorSettings.ini"); // Without the ending, only files the engine knows are found.
	}
	if (!GConfig->Find(GEditorSettingsIni))
	{
		GConfig->Add(GEditorSettingsIni, FConfigFile()).NoSave = true;
	}
	GConfig->SetBool(TEXT("/Script/UnrealEd.CrashReportsPrivacySettings"), TEXT("bSendUnattendedBugReports"), false, GEditorSettingsIni);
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

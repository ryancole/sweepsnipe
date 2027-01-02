// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SweepSnipe.h"
#include "Modules/ModuleManager.h"
#include "Online/CrashReports.h"
#include "Online/SteamLaunch.h"
#include "Settings/GraphicsSettings.h"
#include "UI/HudStyle.h"

class FSweepSnipeModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		if (IsRunningDedicatedServer())
		{
			SweepSnipe::NameServerBuildInCrashReports();
		}
		else
		{
			SweepSnipe::OnlyReportWhenAsked();
			SweepSnipe::RestartInSteamIfNeeded();
			SweepSnipe::CrashIfAskedTo(TEXT("Start"));
			SweepSnipe::HudStyle::Initialize();
			FGraphicsSettings::Initialize();
		}
	}

	virtual void ShutdownModule() override
	{
		SweepSnipe::HudStyle::Shutdown();
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FSweepSnipeModule, SweepSnipe, "SweepSnipe");

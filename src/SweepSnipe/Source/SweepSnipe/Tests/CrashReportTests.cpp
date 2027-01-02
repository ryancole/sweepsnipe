// Copyright Epic Games, Inc. All Rights Reserved.

#include "GenericPlatform/GenericPlatformCrashContext.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Settings/SweepSnipeSettings.h"

#if WITH_DEV_AUTOMATION_TESTS

/** Where players' crash reports go, and what they're told. The rest is tested by crashing: etc/design/crash-reports.md. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeCrashReportTest, "SweepSnipe.Game.CrashReports", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeCrashReportTest::RunTest(const FString& Parameters)
{
	FString Url;
	GConfig->GetString(TEXT("CrashReportClient"), TEXT("DataRouterUrl"), Url, GEngineIni);
	TestEqual(TEXT("They go to the match service"), Url, USweepSnipeSettings::Get().MatchServiceUrl + TEXT("/crashes"));

	FText Told;
	GConfig->GetText(TEXT("CrashContextProperties"), TEXT("CrashReportClientRichText"), Told, GEngineIni);
	TestTrue(TEXT("The window says how long they're kept"), Told.ToString().Contains(TEXT("30 days")));
	TestTrue(TEXT("And isn't cut off"), Told.ToString().Len() < CR_MAX_RICHTEXT_FIELD_CHARS);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

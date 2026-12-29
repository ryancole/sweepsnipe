// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeGameInstance.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeNoDefaultMapTest, "SweepSnipe.Game.NoDefaultMap", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeNoDefaultMapTest::RunTest(const FString& Parameters)
{
	auto IsFine = [](const TCHAR* Name, bool bServer) { return USweepSnipeGameInstance::FindMapProblem(Name, bServer).IsEmpty(); };
	TestTrue(TEXT("A map"), IsFine(TEXT("/Game/Maps/Ropeway"), true));
	TestTrue(TEXT("With options"), IsFine(TEXT("/Game/Maps/Drydock?Bots=1?BotDifficulty=Hard"), true));
	TestTrue(TEXT("An address"), IsFine(TEXT("127.0.0.1:7777"), false));
	TestTrue(TEXT("The game alone starts at the menu"), IsFine(TEXT(""), false));
	TestFalse(TEXT("A server needs a map"), IsFine(TEXT(""), true));
	TestFalse(TEXT("An address won't do"), IsFine(TEXT("LOG=Server.log"), true));
	TestFalse(TEXT("One that isn't there"), IsFine(TEXT("/Game/Maps/Nowhere"), true));
	TestFalse(TEXT("A path that isn't a map's"), IsFine(TEXT("C:/Program Files/Git/Game/Maps/Ropeway"), false));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

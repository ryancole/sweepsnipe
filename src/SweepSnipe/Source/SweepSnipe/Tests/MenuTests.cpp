// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Settings/SweepSnipeSettings.h"
#include "UI/HudStyle.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SweepSnipe;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeMapPicturesTest, "SweepSnipe.Menu.MapPictures", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeMapPicturesTest::RunTest(const FString& Parameters)
{
	for (const FPlayableMap& Map : USweepSnipeSettings::Get().Maps)
	{
		TestNotNull(*(Map.Map.GetAssetName() + TEXT(" has a picture for the menus")), HudStyle::MapPicture(Map.Map));
	}
	TestNull(TEXT("A map without one"), HudStyle::MapPicture(FSoftObjectPath(TEXT("/Game/Maps/None.None"))));
	return true;
}

#endif

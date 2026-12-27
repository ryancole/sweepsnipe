// Copyright Epic Games, Inc. All Rights Reserved.

#include "AIController.h"
#include "Misc/AutomationTest.h"
#include "Player/SweepSnipeCharacter.h"
#include "Settings/SweepSnipeSettings.h"
#include "Tests/TestWorld.h"
#include "Weapons/SniperRifleComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeAutoReloadTest, "SweepSnipe.Reload.TriggerOnEmpty",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeAutoReloadTest::RunTest(const FString& Parameters)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	SweepSnipeTests::FTestWorld Test;
	ASweepSnipeCharacter* Player = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, 0, 91), FRotator::ZeroRotator);
	Test.World->SpawnActor<AAIController>()->Possess(Player);
	USniperRifleComponent* Rifle = Player->GetRifle();
	Test.Run(0.5f);

	auto EmptyMagazine = [&]()
	{
		for (int32 Shot = 0; Shot < Settings.MagazineSize; ++Shot)
		{
			Rifle->PressTrigger();
			Test.Run(Settings.FireIntervalSeconds + 0.1f);
		}
	};

	EmptyMagazine();
	TestEqual(TEXT("Empty"), Rifle->GetMagazineAmmo(), 0);
	TestFalse(TEXT("The last shot alone doesn't reload"), Rifle->IsReloading());

	Rifle->PressTrigger();
	Test.Run(0.1f);
	TestTrue(TEXT("Pulling the trigger does"), Rifle->IsReloading());
	Test.Run(Settings.ReloadSeconds - 0.3f);
	TestTrue(TEXT("For the whole reload time"), Rifle->IsReloading());
	Test.Run(0.4f);
	TestFalse(TEXT("Done"), Rifle->IsReloading());
	TestEqual(TEXT("Full again"), Rifle->GetMagazineAmmo(), Settings.MagazineSize);
	TestEqual(TEXT("From the reserve"), Rifle->GetReserveAmmo(), Settings.MaxReserveAmmo - Settings.MagazineSize);

	// Until there's nothing left to reload with.
	for (int32 Guard = 0; Rifle->GetReserveAmmo() > 0 && Guard < Settings.MaxReserveAmmo; ++Guard)
	{
		EmptyMagazine();
		Rifle->PressTrigger();
		Test.Run(Settings.ReloadSeconds + 0.2f);
	}
	EmptyMagazine();
	Rifle->PressTrigger();
	Test.Run(0.1f);
	TestEqual(TEXT("No rounds left"), Rifle->GetMagazineAmmo() + Rifle->GetReserveAmmo(), 0);
	TestFalse(TEXT("So no reload"), Rifle->IsReloading());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

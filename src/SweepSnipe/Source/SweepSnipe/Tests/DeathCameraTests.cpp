// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/VitalsComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Effects/Corpse.h"
#include "Misc/AutomationTest.h"
#include "Player/DeathCamera.h"
#include "Player/SweepSnipeCharacter.h"
#include "Settings/SweepSnipeSettings.h"
#include "Tests/TestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeFallCameraTest, "SweepSnipe.Player.FallCamera", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeFallCameraTest::RunTest(const FString& Parameters)
{
	SweepSnipeTests::FTestWorld Test;
	Test.World->GetWorldSettings()->KillZ = -800.f;
	const FVector Start(20000.0, 0.0, -810.0); // Clear of the test world's floor.
	const ASweepSnipeCharacter* Faller = Test.World->SpawnActor<ASweepSnipeCharacter>(Start, FRotator::ZeroRotator);
	FDeathBlow Blow;
	Blow.bFell = true;
	const TWeakObjectPtr<ACorpse> Corpse = ACorpse::Spawn(*Faller->GetMesh(), nullptr, FVector(300.0, 0.0, -1200.0), Blow);
	if (!TestTrue(TEXT("A body"), Corpse.IsValid()))
	{
		return false;
	}
	FDeathCamera Camera;
	const FVector Eye = Start + FVector(0.0, 0.0, 70.0);
	Camera.Start(*Test.World, Eye, FRotator::ZeroRotator, Corpse.Get(), nullptr, true);

	const float Distance = USweepSnipeSettings::Get().DeathCameraDistance;
	double Furthest = 0.0;
	double WorstAngle = 0.0;
	FVector Location;
	FRotator Rotation;
	for (float Time = 0.f; Time < 2.f; Time += 1.f / 60.f)
	{
		Test.Run(1.f / 60.f);
		if (!TestTrue(TEXT("The body falls on past the Kill Z"), Corpse.IsValid()))
		{
			return false;
		}
		Camera.Update(*Test.World, 1.f / 60.f, false, Location, Rotation);
		if (Time > USweepSnipeSettings::Get().DeathCameraPullBackSeconds)
		{
			const FVector ToBody = Corpse->GetCenter() - Location;
			Furthest = FMath::Max(Furthest, ToBody.Size());
			WorstAngle = FMath::Max(WorstAngle, FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(ToBody.GetSafeNormal(), Rotation.Vector()))));
		}
	}
	TestTrue(TEXT("It's far down by now"), Corpse->GetCenter().Z < Start.Z - 2500.0);
	TestTrue(FString::Printf(TEXT("The camera goes down with it (at most %.0f cm off)"), Furthest), Furthest < Distance + 100.0);
	TestTrue(FString::Printf(TEXT("Looking at it all the way (at worst %.0f degrees off)"), WorstAngle), WorstAngle < 15.0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

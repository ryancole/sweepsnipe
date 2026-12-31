// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Tests/TestWorld.h"
#include "World/SurgeVent.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeSurgeVentTest, "SweepSnipe.World.SurgeVent", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeSurgeVentTest::RunTest(const FString& Parameters)
{
	const FVector From(100, 200, -400);
	for (const FVector& To : { FVector(1300, 900, 500), FVector(-900, 200, -1000), FVector(100, 200, -400) })
	{
		const FVector Velocity = ASurgeVent::ThrowVelocity(From, To, 400.0, 980.0);
		const double Top = FMath::Max(From.Z, To.Z) + 400.0;
		TestEqual(TEXT("It rises as far as asked"), From.Z + FMath::Square(Velocity.Z) / (2.0 * 980.0), Top, 0.01);
		const double Seconds = Velocity.Z / 980.0 + FMath::Sqrt(2.0 * (Top - To.Z) / 980.0);
		const FVector End = From + Velocity * Seconds - FVector(0, 0, 0.5 * 980.0 * Seconds * Seconds);
		TestTrue(TEXT("It comes down on the target"), End.Equals(To, 0.01));
	}

	SweepSnipeTests::FTestWorld Test;
	ASurgeVent* Vent = Test.World->SpawnActor<ASurgeVent>(FVector(500, 0, 0), FRotator(0, 90, 0));
	Vent->Target = FVector(1000, 0, 0);
	TestEqual(TEXT("The target turns with it"), Vent->GetTarget(), FVector(500, 1000, 0));
	TestTrue(TEXT("On it"), ASurgeVent::FindAt(*Test.World, FVector(580, 0, 2)) == Vent);
	TestNull(TEXT("Beside it"), ASurgeVent::FindAt(*Test.World, FVector(620, 0, 2)));
	TestNull(TEXT("Over it"), ASurgeVent::FindAt(*Test.World, FVector(500, 0, 200)));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

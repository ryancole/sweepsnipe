// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Tests/TestWorld.h"
#include "World/Ropeway.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeRopewayTest, "SweepSnipe.World.Ropeway", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeRopewayTest::RunTest(const FString& Parameters)
{
	SweepSnipeTests::FTestWorld Test;
	ARopeway* Ropeway = Test.World->SpawnActorDeferred<ARopeway>(ARopeway::StaticClass(), FTransform(FVector(0, 0, 500)));
	Ropeway->Path = { FVector(0, 0, 0), FVector(1000, 0, 0), FVector(1000, 1000, 0), FVector(0, 1000, 0) };
	Ropeway->CarMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	Ropeway->NumCars = 2;
	Ropeway->Speed = 500.f;
	Ropeway->FinishSpawning(FTransform(FVector(0, 0, 500)));

	TestEqual(TEXT("The rope closes"), Ropeway->GetLength(), 4000.0);
	TestEqual(TEXT("Along a side"), Ropeway->GetCarTransform(1500.0).GetLocation(), FVector(1000, 500, 0));
	TestEqual(TEXT("Facing along it"), Ropeway->GetCarTransform(1500.0).Rotator().Yaw, 90.0, 0.01);
	TestEqual(TEXT("Back to the start"), Ropeway->GetCarTransform(3750.0).GetLocation(), FVector(0, 250, 0));
	TestEqual(TEXT("And round again"), Ropeway->GetCarTransform(5500.0).GetLocation(), FVector(1000, 500, 0));
	TestEqual(TEXT("Either way"), Ropeway->GetCarTransform(-250.0).GetLocation(), FVector(0, 250, 0));

	Test.Run(1.f);
	TArray<UStaticMeshComponent*> Cars;
	Ropeway->GetComponents(Cars);
	if (TestEqual(TEXT("Cars"), Cars.Num(), 2))
	{
		const FVector Expected = Ropeway->GetActorTransform().TransformPosition(Ropeway->GetCarTransform(Test.World->GetTimeSeconds() * 500.0).GetLocation());
		TestTrue(TEXT("They go by the clock"), FVector::Dist(Cars[0]->GetComponentLocation(), Expected) < 1.0);
		FHitResult Hit;
		FCollisionObjectQueryParams Objects;
		Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
		const FVector At = Cars[0]->GetComponentLocation();
		TestTrue(TEXT("They stop shots"), Test.World->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 300), At, Objects) && Hit.GetComponent() == Cars[0]);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

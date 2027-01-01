// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/VitalsComponent.h"
#include "Effects/Blood.h"
#include "Effects/BulletMark.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#include "Settings/SweepSnipeSettings.h"
#include "Tests/TestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SweepSnipeBloodTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	template <typename T>
	TArray<T*> All(UWorld* World)
	{
		TArray<T*> Result;
		for (TActorIterator<T> It(World); It; ++It)
		{
			Result.Add(*It);
		}
		return Result;
	}
}

using namespace SweepSnipeBloodTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeBloodTest, "SweepSnipe.Effects.Blood", TestFlags)
bool FSweepSnipeBloodTest::RunTest(const FString& Parameters)
{
	SweepSnipeTests::FTestWorld Test;
	Test.Box(FVector(200, 0, 200), FVector(1, 10, 4)); // A wall behind the target, whose near face is at X 150.
	ASweepSnipeDummy* Dummy = Test.Dummy(FVector::ZeroVector);
	UVitalsComponent* Vitals = Dummy->FindComponentByClass<UVitalsComponent>();
	const FVector Chest(-18, 0, 130);

	Vitals->ApplyHit(EDamageSection::Body, 1.f, nullptr, Chest, FVector::ForwardVector);
	TArray<ABloodSpray*> Sprays = All<ABloodSpray>(Test.World);
	if (TestEqual(TEXT("A bullet draws blood"), Sprays.Num(), 1))
	{
		TestTrue(TEXT("Where it hit"), Sprays[0]->GetActorLocation().Equals(Chest, 1.0));
	}
	Test.Run(2.5f);
	TestEqual(TEXT("The spray is soon gone"), All<ABloodSpray>(Test.World).Num(), 0);
	const TArray<ABloodStain*> Stains = All<ABloodStain>(Test.World);
	TestTrue(TEXT("It leaves stains"), Stains.Num() > 0);
	TestTrue(TEXT("On the wall behind"), Stains.ContainsByPredicate([](const ABloodStain* Stain) { return Stain->GetActorForwardVector().X > 0.9; }));
	TestTrue(TEXT("And the ground"), Stains.ContainsByPredicate([](const ABloodStain* Stain) { return Stain->GetActorForwardVector().Z < -0.9; }));

	Vitals->ResetVitals();
	Vitals->ApplyMelee(1.f, false, nullptr, Chest, FVector::ForwardVector, false);
	TestEqual(TEXT("A melee attack draws blood"), All<ABloodSpray>(Test.World).Num(), 1);

	Vitals->ApplyBlast(0.f, true, nullptr, FVector(-300, 0, 0), FVector::ForwardVector, EWeaponKind::Grenade);
	Sprays = All<ABloodSpray>(Test.World);
	TestEqual(TEXT("So does a grenade"), Sprays.Num(), 2);
	TestTrue(TEXT("From the victim, not the explosion"), !Sprays.ContainsByPredicate([](const ABloodSpray* Spray) { return Spray->GetActorLocation().X < -100.0; }));

	Vitals->ApplyHit(EDamageSection::Body, 1.f, nullptr, Chest, FVector::ForwardVector);
	TestEqual(TEXT("A hit that does no damage draws none"), All<ABloodSpray>(Test.World).Num(), 2);

	ABulletMark::Place(Test.World, FVector(0, 500, 0), FVector::UpVector, ESurface::Stone);
	const int32 Most = USweepSnipeSettings::Get().MaxBloodStains;
	for (int32 Index = 0; Index <= Most; ++Index)
	{
		ABloodStain::Place(Test.World, FVector(Index, 500, 0), FVector::UpVector);
	}
	TestEqual(TEXT("Never more stains than the limit"), All<ABloodStain>(Test.World).Num(), Most);
	TestEqual(TEXT("They don't push out bullet marks"), All<ABulletMark>(Test.World).Num(), 1);
	return true;
}

#endif

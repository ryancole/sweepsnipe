// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/BallisticsMath.h"
#include "Combat/SweepSnipeSimSubsystem.h"
#include "Components/DecalComponent.h"
#include "Effects/BulletMark.h"
#include "Effects/Surface.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Settings/SweepSnipeSettings.h"
#include "Tests/TestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SweepSnipeBulletMarkTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	TArray<ABulletMark*> Marks(UWorld* World)
	{
		TArray<ABulletMark*> Result;
		for (TActorIterator<ABulletMark> It(World); It; ++It)
		{
			Result.Add(*It);
		}
		return Result;
	}

	/** Whether the mark covers Point on a surface that faces against Into. */
	bool Covers(const ABulletMark* Mark, const FVector& Point, const FVector& Into)
	{
		const FVector Local = Mark->GetActorTransform().InverseTransformPosition(Point);
		const FVector Reach = Mark->FindComponentByClass<UDecalComponent>()->DecalSize;
		return Mark->GetActorForwardVector().Equals(Into, 0.01) && FMath::Abs(Local.X) < Reach.X && FVector2D(Local.Y, Local.Z).Size() < 0.5;
	}

	void Shoot(UWorld* World, const FVector& Origin, const FVector& Direction)
	{
		SweepSnipe::Ballistics::FSweepSurface Surface;
		Surface.Prev.Origin = Surface.Cur.Origin = Origin;
		Surface.Prev.Direction = Surface.Cur.Direction = Direction;
		World->GetSubsystem<USweepSnipeSimSubsystem>()->FireCosmeticShot(nullptr, Surface, false);
	}
}

using namespace SweepSnipeBulletMarkTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeBulletMarkTest, "SweepSnipe.Effects.BulletMarks", TestFlags)
bool FSweepSnipeBulletMarkTest::RunTest(const FString& Parameters)
{
	SweepSnipeTests::FTestWorld Test;
	Test.Box(FVector(1000, 0, 200), FVector(1, 10, 4)); // A wall whose near face is at X 950.

	Shoot(Test.World, FVector(0, 0, 160), FVector::ForwardVector);
	TArray<ABulletMark*> Found = Marks(Test.World);
	if (TestEqual(TEXT("A shot at the wall leaves a mark"), Found.Num(), 1))
	{
		TestTrue(TEXT("Where it hit, into the wall"), Covers(Found[0], FVector(950, 0, 160), FVector::ForwardVector));
		TestTrue(TEXT("Also on detail drawn in front of the wall's collision"), Covers(Found[0], FVector(932, 0, 160), FVector::ForwardVector));
	}

	Shoot(Test.World, FVector(0, 0, 160), FVector::DownVector);
	Found = Marks(Test.World);
	TestEqual(TEXT("So does one at the ground"), Found.Num(), 2);
	TestTrue(TEXT("On the ground"), Found.ContainsByPredicate([](const ABulletMark* Mark) { return Covers(Mark, FVector::ZeroVector, FVector::DownVector); }));

	Shoot(Test.World, FVector(0, 0, 160), FVector::UpVector);
	TestEqual(TEXT("One at the sky leaves none"), Marks(Test.World).Num(), 2);

	TSet<UMaterialInterface*> Looks;
	for (const ESurface Surface : { ESurface::Stone, ESurface::Metal, ESurface::Wood, ESurface::Earth })
	{
		const int32 Before = Marks(Test.World).Num();
		ABulletMark::Place(Test.World, FVector(0, 300, 0), FVector::UpVector, Surface);
		Found = Marks(Test.World);
		if (TestEqual(TEXT("Each surface takes a mark"), Found.Num(), Before + 1))
		{
			Looks.Add(Found.Last()->FindComponentByClass<UDecalComponent>()->GetDecalMaterial());
		}
	}
	TestEqual(TEXT("And each has its own"), Looks.Num(), 4);

	const int32 Most = USweepSnipeSettings::Get().MaxBulletMarks;
	for (int32 Index = 0; Index < Most; ++Index)
	{
		ABulletMark::Place(Test.World, FVector(Index, 500, 0), FVector::UpVector, ESurface::Stone);
	}
	Found = Marks(Test.World);
	TestEqual(TEXT("Never more than the limit"), Found.Num(), Most);
	TestTrue(TEXT("The oldest go first"), !Found.ContainsByPredicate([](const ABulletMark* Mark) { return Mark->GetActorLocation().Y < 499.0; }));
	return true;
}

#endif

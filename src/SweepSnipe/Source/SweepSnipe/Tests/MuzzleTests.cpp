// Copyright Epic Games, Inc. All Rights Reserved.

#include "Components/StaticMeshComponent.h"
#include "Effects/PlasmaSmokeMath.h"
#include "Effects/ShotEffects.h"
#include "Engine/StaticMesh.h"
#include "Misc/AutomationTest.h"
#include "Player/SweepSnipeCharacter.h"
#include "Tests/TestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeMuzzleTest, "SweepSnipe.Effects.Muzzle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeMuzzleTest::RunTest(const FString& Parameters)
{
	SweepSnipeTests::FTestWorld Test;
	ASweepSnipeCharacter* Player = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, 0, 91), FRotator::ZeroRotator);
	Test.Run(0.5f);
	const FVector Eye = Player->GetPawnViewLocation();
	const UStaticMeshComponent* Rifle = Player->GetWorldRifle();
	const double End = Rifle->GetStaticMesh()->GetBoundingBox().Max.X;

	const FVector Far = ShotEffects::MuzzleLocation(Player, Eye, Eye + FVector(5000, 0, 0));
	const FVector OnRifle = Rifle->GetComponentTransform().InverseTransformPosition(Far);
	TestTrue(TEXT("Others see shots leave the end of the barrel"), OnRifle.Equals(FVector(End, 0.0, ASweepSnipeCharacter::RifleBoreHeightCm), 0.1));

	const FVector Near = ShotEffects::MuzzleLocation(Player, Eye, Eye + FVector(60, 0, 0));
	TestTrue(TEXT("Not past a wall that the barrel reaches through"), Near.X - Eye.X > 0.0 && Near.X - Eye.X < 60.0);
	TestTrue(TEXT("But on the same line from the eye"), (Near - Eye).GetSafeNormal().Equals((Far - Eye).GetSafeNormal(), 0.001));

	const FVector Nobody = ShotEffects::MuzzleLocation(nullptr, Eye, Eye + FVector(5000, 0, 0));
	TestTrue(TEXT("Without a rifle, beside and below the eye"), Nobody.X > Eye.X && Nobody.Y > Eye.Y && Nobody.Z < Eye.Z);

	FRandomStream Random(3);
	for (const SweepSnipe::PlasmaSmoke::FPuff& Puff : SweepSnipe::PlasmaSmoke::BuildMuzzleFlash(FVector3f(1.f, 0.f, 0.f), 450.f, Random))
	{
		TestTrue(TEXT("The flash goes forward, and is soon gone"), Puff.Velocity.X > 0.f && SweepSnipe::PlasmaSmoke::Evaluate(Puff, 0.1f).Opacity == 0.f);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

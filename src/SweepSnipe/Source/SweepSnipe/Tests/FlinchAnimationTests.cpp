// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/DamageSectionsComponent.h"
#include "Combat/VitalsComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Misc/AutomationTest.h"
#include "Player/FlinchAnimation.h"
#include "Player/SweepSnipeCharacter.h"
#include "Tests/TestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeFlinchTest, "SweepSnipe.Flinch.Jolt", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeFlinchTest::RunTest(const FString& Parameters)
{
	using namespace SweepSnipe::FlinchAnimation;
	FHit Front; // Going backward, into the left of the chest.
	Front.Direction = FVector(0.0, -1.0, 0.0);
	Front.Offset = FVector(15.0, 10.0, 0.0);
	for (const float Seconds : { -1.f, 0.f, 0.00001f, FlinchSeconds - 0.00001f, FlinchSeconds, 2.f })
	{
		const FPose Pose = Evaluate(Front, Seconds);
		TestTrue(TEXT("Starts and ends at rest"), Pose.Push.IsNearlyZero(0.01) && Pose.RifleTurn.IsNearlyZero(0.01) && FMath::IsNearlyZero(Pose.TorsoTwist, 0.01f));
	}
	const FPose Peak = Evaluate(Front, 0.05f);
	TestTrue(TEXT("Knocked back"), Peak.Push.Y < -2.0);
	TestTrue(TEXT("The shoulder that was hit goes back"), Peak.TorsoTwist < -5.f);
	TestTrue(TEXT("The muzzle jumps"), Peak.RifleTurn.Pitch > 2.0);

	FHit Side; // Going left, into the right shoulder.
	Side.Direction = FVector(1.0, 0.0, 0.0);
	Side.Offset = FVector(-20.0, 0.0, 0.0);
	TestTrue(TEXT("From the right, the muzzle swings left"), Evaluate(Side, 0.05f).RifleTurn.Yaw < -3.0);

	TArray<FHit> Many;
	Many.Init(Front, 6);
	const FPose Most = Evaluate(Many, 0.05);
	TestTrue(TEXT("Many at once go no further than they may"), Most.Push.Size() <= FurthestPush + 0.01 && FMath::Abs(Most.TorsoTwist) <= FurthestTwist + 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeFlinchBodyTest, "SweepSnipe.Flinch.BodyOthersSee", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeFlinchBodyTest::RunTest(const FString& Parameters)
{
	using SweepSnipe::Ballistics::FSectionCapsule;
	SweepSnipeTests::FTestWorld Test;
	auto Spawn = [&Test](double Y) { return Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, Y, 91), FRotator::ZeroRotator); };
	ASweepSnipeCharacter* Hit = Spawn(0.0);
	ASweepSnipeCharacter* Idle = Spawn(500.0); // Breathes just the same.
	Test.Run(0.5f);
	const FVector Apart = Hit->GetActorLocation() - Idle->GetActorLocation();
	auto Moved = [&](const TCHAR* Bone) { return Hit->GetMesh()->GetSocketLocation(Bone) - Idle->GetMesh()->GetSocketLocation(Bone) - Apart; };
	auto OnRifle = [Hit](const TCHAR* Bone) { return Hit->GetWorldRifle()->GetComponentTransform().InverseTransformPosition(Hit->GetMesh()->GetSocketLocation(Bone)); };
	const FVector Left = OnRifle(TEXT("hand_l"));
	const FVector Right = OnRifle(TEXT("hand_r"));
	auto Capsules = [](const ASweepSnipeCharacter* Who)
	{
		TArray<FSectionCapsule> Result;
		Who->FindComponentByClass<UDamageSectionsComponent>()->GetCurrentCapsules(0, Result);
		return Result;
	};

	// Shot from the front, in the left shoulder, as the server applies it.
	UVitalsComponent* Vitals = Hit->FindComponentByClass<UVitalsComponent>();
	Vitals->ApplyHit(EDamageSection::Body, 0.1f, nullptr, Hit->GetMesh()->GetSocketLocation(TEXT("upperarm_l")), FVector(-1.0, 0.0, 0.0));
	TestFalse(TEXT("Alive"), Vitals->IsDead());

	double Shoulder = 0.0, Head = 0.0, Slipped = 0.0, Sections = 0.0, Feet = 0.0;
	for (int32 Frame = 0; Frame < 30; ++Frame)
	{
		Test.Run(1.f / 60.f);
		Shoulder = FMath::Max(Shoulder, -Moved(TEXT("upperarm_l")).X);
		Head = FMath::Max(Head, Moved(TEXT("head")).Size());
		Feet = FMath::Max3(Feet, Moved(TEXT("foot_l")).Size(), Moved(TEXT("foot_r")).Size());
		Slipped = FMath::Max3(Slipped, FVector::Dist(OnRifle(TEXT("hand_l")), Left), FVector::Dist(OnRifle(TEXT("hand_r")), Right));
		const TArray<FSectionCapsule> Mine = Capsules(Hit), Theirs = Capsules(Idle);
		for (int32 Index = 0; Index < FMath::Min(Mine.Num(), Theirs.Num()); ++Index)
		{
			Sections = FMath::Max3(Sections, (Mine[Index].A - Theirs[Index].A - Apart).Size(), (Mine[Index].B - Theirs[Index].B - Apart).Size());
		}
	}
	AddInfo(FString::Printf(TEXT("FLINCH shoulder back %.1f cm, head moved %.2f, feet %.2f, hands slip %.2f, damage sections %.3f"), Shoulder, Head, Feet, Slipped, Sections));
	TestTrue(TEXT("The shoulder is knocked back"), Shoulder > 4.0);
	TestTrue(TEXT("The head, which others aim at, stays put"), Head < 0.1);
	TestTrue(TEXT("So do the feet"), Feet < 0.1);
	TestTrue(TEXT("Both hands stay on the gun"), Slipped < 1.0);
	TestTrue(TEXT("Shots don't see it"), Sections < 0.05);
	TestTrue(TEXT("Then it's still again"), Moved(TEXT("upperarm_l")).Size() < 0.1);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

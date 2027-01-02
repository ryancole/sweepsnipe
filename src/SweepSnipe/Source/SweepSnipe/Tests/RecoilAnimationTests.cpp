// Copyright Epic Games, Inc. All Rights Reserved.

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Misc/AutomationTest.h"
#include "Player/RecoilAnimation.h"
#include "Player/SweepSnipeCharacter.h"
#include "Settings/SweepSnipeSettings.h"
#include "Tests/TestWorld.h"
#include "Weapons/SniperRifleComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SweepSnipeRecoilTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

using namespace SweepSnipeRecoilTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeRecoilTest, "SweepSnipe.Recoil.Kick", TestFlags)
bool FSweepSnipeRecoilTest::RunTest(const FString& Parameters)
{
	using namespace SweepSnipe::RecoilAnimation;
	for (const float Seconds : { -1.f, 0.f, 0.00001f, RecoilSeconds - 0.00001f, RecoilSeconds, 2.f })
	{
		for (const FPose& Pose : { Evaluate(Seconds), EvaluateBody(Seconds) })
		{
			TestTrue(TEXT("Starts and ends at rest"), Pose.RifleOffset.IsNearlyZero(0.01) && Pose.RifleTurn.IsNearlyZero(0.01) && Pose.ElbowLag.IsNearlyZero(0.01) && FMath::IsNearlyZero(Pose.TorsoTwist, 0.01f));
		}
	}
	const FPose Peak = Evaluate(0.05f);
	TestTrue(TEXT("Back and up at once"), Peak.RifleOffset.X < -5.0 && Peak.RifleTurn.Pitch > 1.0);
	TestTrue(TEXT("Mostly over in a quarter of a second"), Evaluate(0.25f).RifleOffset.Size() < 1.5 && FMath::Abs(Evaluate(0.25f).RifleTurn.Pitch) < 1.0);
	TestTrue(TEXT("Still before the next shot"), RecoilSeconds < USweepSnipeSettings::Get().FireIntervalSeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeRecoilBodyTest, "SweepSnipe.Recoil.BodyOthersSee", TestFlags)
bool FSweepSnipeRecoilBodyTest::RunTest(const FString& Parameters)
{
	SweepSnipeTests::FTestWorld Test;
	auto Spawn = [&Test](double Y) { return Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, Y, 91), FRotator::ZeroRotator); };
	ASweepSnipeCharacter* Shooter = Spawn(0.0);
	ASweepSnipeCharacter* Idle = Spawn(500.0); // Breathes just the same, without firing.
	Test.Run(0.5f);
	const FVector Apart = Shooter->GetActorLocation() - Idle->GetActorLocation();
	auto Moved = [&](const TCHAR* Bone) { return Shooter->GetMesh()->GetSocketLocation(Bone) - Idle->GetMesh()->GetSocketLocation(Bone) - Apart; };
	auto OnRifle = [Shooter](const TCHAR* Bone) { return Shooter->GetWorldRifle()->GetComponentTransform().InverseTransformPosition(Shooter->GetMesh()->GetSocketLocation(Bone)); };
	const FVector Left = OnRifle(TEXT("hand_l"));
	const FVector Right = OnRifle(TEXT("hand_r"));

	Shooter->GetRifle()->OnShotShown.Broadcast();
	double Back = 0.0, Shoulder = 0.0, Slipped = 0.0, Head = 0.0;
	for (int32 Frame = 0; Frame < 36; ++Frame)
	{
		Test.Run(1.f / 60.f);
		Back = FMath::Max(Back, -Moved(TEXT("hand_r")).X);
		Shoulder = FMath::Max(Shoulder, -Moved(TEXT("upperarm_r")).X);
		Head = FMath::Max(Head, Moved(TEXT("head")).Size());
		Slipped = FMath::Max3(Slipped, FVector::Dist(OnRifle(TEXT("hand_l")), Left), FVector::Dist(OnRifle(TEXT("hand_r")), Right));
	}
	AddInfo(FString::Printf(TEXT("RECOIL hand back %.1f cm, shoulder %.1f, head moved %.2f, hands slip %.2f"), Back, Shoulder, Head, Slipped));
	TestTrue(TEXT("The gun comes back"), Back > 5.0);
	TestTrue(TEXT("Into a shoulder that gives, enough to see"), Shoulder > 4.0 && Shoulder < 8.0);
	TestTrue(TEXT("With both hands on it"), Slipped < 1.0);
	TestTrue(TEXT("The head, which others aim at, stays put"), Head < 0.1);
	TestTrue(TEXT("Then it's still again"), Moved(TEXT("hand_r")).Size() < 0.1);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Player/ReloadAnimation.h"
#include "Settings/SweepSnipeSettings.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SweepSnipe::ReloadAnimation;

namespace SweepSnipeReloadAnimationTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	FPose At(float Seconds)
	{
		return Evaluate(Seconds / KeyedSeconds);
	}
}

using namespace SweepSnipeReloadAnimationTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeReloadRestTest, "SweepSnipe.Reload.StartsAndEndsAtRest", TestFlags)
bool FSweepSnipeReloadRestTest::RunTest(const FString& Parameters)
{
	for (const float Fraction : { -1.f, 0.f, 1.f, 2.f })
	{
		const FPose Pose = Evaluate(Fraction);
		TestTrue(TEXT("The rifle is where the view holds it"), Pose.RifleOffset.IsNearlyZero() && Pose.RifleTurn.IsNearlyZero());
		TestTrue(TEXT("The bolt is closed"), Pose.Bolt.Equals(FTransform::Identity));
		TestTrue(TEXT("The magazine is in"), Pose.Magazine.Equals(FTransform::Identity));
		TestTrue(TEXT("Both hands are on the rifle"), Pose.LeftHand.Weight == 0.f && Pose.RightHand.Weight == 0.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeReloadOrderTest, "SweepSnipe.Reload.Order", TestFlags)
bool FSweepSnipeReloadOrderTest::RunTest(const FString& Parameters)
{
	const FPose Swap = At(0.45f);
	TestTrue(TEXT("The bolt is back for the magazine swap"), Swap.Bolt.TransformPosition(FVector(-4.8f, 8.6f, 2.2f)).X < -12.f);
	TestTrue(TEXT("The magazine is out"), Swap.Magazine.GetLocation().Z < -25.f);
	const FPose Locked = At(0.8f);
	TestTrue(TEXT("The magazine is in before the bolt closes"), Locked.Magazine.Equals(FTransform::Identity) && !Locked.Bolt.Equals(FTransform::Identity));
	TestTrue(TEXT("The bolt is home before the rifle settles"), At(1.f).Bolt.Equals(FTransform::Identity));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeReloadHandsTest, "SweepSnipe.Reload.HandsHoldWhatMoves", TestFlags)
bool FSweepSnipeReloadHandsTest::RunTest(const FString& Parameters)
{
	const FTransform KnobGrip = At(0.f).RightHand.Grip;
	const FTransform MagazineGrip = At(0.f).LeftHand.Grip;
	FPose Last = At(0.f);
	for (float Time = 0.f; Time <= KeyedSeconds; Time += 0.005f)
	{
		const FPose Pose = At(Time);
		if (!Pose.Bolt.Equals(FTransform::Identity) && Time > 0.1f)
		{
			TestEqual(TEXT("The right hand is on the bolt while it moves"), Pose.RightHand.Weight, 1.f);
		}
		if (Pose.Magazine.GetLocation().Size() > 1.f)
		{
			TestTrue(TEXT("The left hand is on the magazine while it moves"), Pose.LeftHand.Weight > 0.99f);
		}
		TestTrue(TEXT("The right hand moves with the bolt"), Pose.RightHand.Grip.Equals(KnobGrip * Pose.Bolt, 0.01f));
		TestTrue(TEXT("The left hand moves with the magazine"), Pose.LeftHand.Grip.Equals(MagazineGrip * Pose.Magazine, 0.01f));
		TestTrue(TEXT("The rifle never jumps"), FVector::Dist(Pose.RifleOffset, Last.RifleOffset) < 1.5f && Pose.RifleTurn.Equals(Last.RifleTurn, 4.f));
		Last = Pose;
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeBoltCycleTest, "SweepSnipe.Reload.BoltCycle", TestFlags)
bool FSweepSnipeBoltCycleTest::RunTest(const FString& Parameters)
{
	for (const float Seconds : { 0.f, ShotCycleSeconds })
	{
		const FPose Pose = EvaluateShotCycle(Seconds);
		TestTrue(TEXT("Starts and ends at rest"), Pose.Bolt.Equals(FTransform::Identity) && Pose.RifleOffset.IsNearlyZero() && Pose.RifleTurn.IsNearlyZero());
	}
	TestTrue(TEXT("Opens as far as a reload does"), FMath::IsNearlyEqual(EvaluateShotCycle(0.06f).Bolt.GetLocation().X, At(0.45f).Bolt.GetLocation().X, 0.01));
	TestTrue(TEXT("Shut as its sound clicks"), EvaluateShotCycle(BoltCycleSeconds).Bolt.Equals(FTransform::Identity));
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	TestTrue(TEXT("At rest before the next shot"), Settings.CycleDelaySeconds + ShotCycleSeconds < Settings.FireIntervalSeconds);
	return true;
}

#endif

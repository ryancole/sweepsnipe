// Copyright Epic Games, Inc. All Rights Reserved.

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/AutomationTest.h"
#include "Player/SweepSnipeCharacter.h"
#include "Player/ThrowAnimation.h"
#include "Settings/SweepSnipeSettings.h"
#include "Tests/TestWorld.h"
#include "Weapons/GrenadeComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SweepSnipe::ThrowAnimation;

namespace SweepSnipeThrowAnimationTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

using namespace SweepSnipeThrowAnimationTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeThrowRestTest, "SweepSnipe.Throw.StartsAndEndsAtRest", TestFlags)
bool FSweepSnipeThrowRestTest::RunTest(const FString& Parameters)
{
	for (const float Seconds : { -1.f, 0.f, 0.00001f, KeyedSeconds - 0.00001f, KeyedSeconds, 2.f })
	{
		for (const FPose& Pose : { Evaluate(Seconds, KeyedReleaseSeconds, KeyedSeconds), EvaluateBody(Seconds, KeyedReleaseSeconds, KeyedSeconds) })
		{
			TestTrue(TEXT("The rifle is where it's normally held"), Pose.RifleOffset.IsNearlyZero(0.01) && Pose.RifleTurn.IsNearlyZero(0.01));
			TestTrue(TEXT("The hand is on the rifle, empty"), FMath::IsNearlyZero(Pose.LeftHand.Weight, 0.001f) && !Pose.bHoldingGrenade);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeThrowReleaseTest, "SweepSnipe.Throw.LetsGoOnTime", TestFlags)
bool FSweepSnipeThrowReleaseTest::RunTest(const FString& Parameters)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const TPair<float, float> Timings[] = { { Settings.GrenadeReleaseSeconds, Settings.GrenadeThrowSeconds }, { 0.5f, 1.f }, { 0.f, 0.6f }, { 0.4f, 0.4f } };
	for (const auto& [Release, Total] : Timings)
	{
		bool bHeld = false;
		for (float Seconds = 0.f; Seconds <= Total; Seconds += 0.005f)
		{
			const FPose Pose = Evaluate(Seconds, Release, Total);
			TestFalse(TEXT("Always somewhere"), Pose.LeftHand.Grip.ContainsNaN() || Pose.RifleOffset.ContainsNaN());
			if (Pose.bHoldingGrenade)
			{
				bHeld = true;
				TestTrue(TEXT("Gone from the hand once released"), Seconds < Release);
				TestTrue(TEXT("Off the rifle while holding it"), Pose.LeftHand.Weight > 0.99f);
			}
		}
		TestEqual(TEXT("Seen in the hand, unless it leaves at once"), bHeld, Release > 0.f);
	}
	const FVector Early = Evaluate(KeyedReleaseSeconds - 0.03f, KeyedReleaseSeconds, KeyedSeconds).Grenade.GetLocation();
	const FVector Late = Evaluate(KeyedReleaseSeconds - 0.001f, KeyedReleaseSeconds, KeyedSeconds).Grenade.GetLocation();
	TestTrue(TEXT("Moving forward as it's let go"), Late.X - Early.X > 3.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeThrowBodyTest, "SweepSnipe.Throw.BodyOthersSee", TestFlags)
bool FSweepSnipeThrowBodyTest::RunTest(const FString& Parameters)
{
	for (const bool bCrouched : { false, true })
	{
		for (const float Pitch : { -60.f, 0.f, 60.f })
		{
			SweepSnipeTests::FTestWorld Test;
			ASweepSnipeCharacter* Player = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, 0, 91), FRotator::ZeroRotator);
			Player->GetCharacterMovement()->bRunPhysicsWithNoController = true;
			Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
			Player->SetRemoteViewPitch(Pitch);
			if (bCrouched)
			{
				Player->Crouch();
			}
			TArray<UStaticMeshComponent*> Parts;
			Player->GetComponents(Parts);
			UStaticMeshComponent* const* Grenade = Parts.FindByPredicate([](const UStaticMeshComponent* Part) { return Part->GetName() == TEXT("WorldGrenade"); });
			UStaticMeshComponent* const* Rifle = Parts.FindByPredicate([](const UStaticMeshComponent* Part) { return Part->GetName() == TEXT("WorldRifle"); });
			if (!TestNotNull(TEXT("Grenade"), Grenade) || !TestNotNull(TEXT("Rifle"), Rifle))
			{
				return false;
			}
			Test.Run(1.5f);
			auto LeftHandOnRifle = [&]() { return (*Rifle)->GetComponentTransform().InverseTransformPosition(Player->GetMesh()->GetSocketLocation(TEXT("hand_l"))); };
			const FVector Rest = LeftHandOnRifle();
			TestFalse(TEXT("Empty-handed"), (*Grenade)->IsVisible());

			Player->GetGrenades()->PressThrow();
			bool bSeen = false;
			FVector LastHeld = FVector::ZeroVector;
			double Furthest = 0.0;
			for (int32 Frame = 0; Frame < 60; ++Frame)
			{
				Test.Run(1.f / 60.f);
				Furthest = FMath::Max(Furthest, FVector::Dist(LeftHandOnRifle(), Rest));
				if ((*Grenade)->IsVisible())
				{
					bSeen = true;
					LastHeld = (*Grenade)->GetComponentLocation();
				}
			}
			const double Gap = FVector::Dist(LastHeld, UGrenadeComponent::GetHandLocation(Player->GetPawnViewLocation(), FRotator(Pitch, 0.f, 0.f)));
			AddInfo(FString::Printf(TEXT("THROW %s aim %.0f: let go %.0f cm from where the grenade appears"), bCrouched ? TEXT("crouched") : TEXT("standing"), Pitch, Gap));
			TestTrue(TEXT("The grenade is seen in the hand, then gone"), bSeen && !(*Grenade)->IsVisible());
			TestTrue(TEXT("The hand leaves the rifle"), Furthest > 25.0);
			TestTrue(TEXT("It lets go near where the real one appears"), Gap < 35.0);
			TestTrue(TEXT("The hand is back on the rifle"), FVector::Dist(LeftHandOnRifle(), Rest) < 3.0);
		}
	}
	return true;
}

#endif

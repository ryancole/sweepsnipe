// Copyright Epic Games, Inc. All Rights Reserved.

#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/AutomationTest.h"
#include "Player/BodyMeshComponent.h"
#include "Player/SweepSnipeCharacter.h"
#include "Tests/TestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SweepSnipeTurnInPlaceTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	const TCHAR* const FootBones[] = { TEXT("foot_l"), TEXT("foot_r") };

	struct FPlayer
	{
		SweepSnipeTests::FTestWorld Test;
		ASweepSnipeCharacter* Player;
		const UBodyMeshComponent* Body;

		FPlayer()
		{
			Player = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, 0, 91), FRotator::ZeroRotator);
			Player->GetCharacterMovement()->bRunPhysicsWithNoController = true;
			Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
			Body = CastChecked<UBodyMeshComponent>(Player->GetMesh());
			Test.Run(0.5f);
		}

		FVector Bone(const TCHAR* Name) const { return Body->GetSocketLocation(Name); }

		/** As the body sees it. */
		FVector Local(const TCHAR* Name) const { return Body->GetComponentTransform().InverseTransformPosition(Bone(Name)); }

		void Turn(float Degrees)
		{
			Player->AddActorWorldRotation(FRotator(0.f, Degrees, 0.f));
			Test.Run(1.f / 60.f);
		}
	};
}

using namespace SweepSnipeTurnInPlaceTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeTurnInPlaceTest, "SweepSnipe.Combat.TurnInPlace", TestFlags)
bool FSweepSnipeTurnInPlaceTest::RunTest(const FString& Parameters)
{
	for (const bool bCrouched : { false, true })
	{
		FPlayer P;
		P.Player->GetMesh()->GlobalAnimRateScale = 0.f; // Breathing would move the body too.
		if (bCrouched)
		{
			P.Player->Crouch();
		}
		P.Test.Run(1.5f);
		const TCHAR* Stance = bCrouched ? TEXT("crouched") : TEXT("standing");
		const FVector RestFeet[] = { P.Local(FootBones[0]), P.Local(FootBones[1]) };
		const FVector Planted[] = { P.Bone(FootBones[0]), P.Bone(FootBones[1]) };
		const FVector Head = P.Local(TEXT("head"));

		// A little way round, only the body above the legs turns.
		double Slid = 0.0;
		for (int32 Frame = 0; Frame < 30; ++Frame)
		{
			P.Turn(1.f);
			Slid = FMath::Max3(Slid, FVector::Dist(P.Bone(FootBones[0]), Planted[0]), FVector::Dist(P.Bone(FootBones[1]), Planted[1]));
		}
		AddInfo(FString::Printf(TEXT("TURN %s: feet slid %.2f cm in the first 30 degrees"), Stance, Slid));
		TestTrue(TEXT("The feet stay planted at first"), Slid < 1.0);
		P.Test.Run(2.f);
		TestTrue(TEXT("They come round once the turn has stopped"), FVector::Dist(P.Local(FootBones[0]), RestFeet[0]) < 1.0 && FVector::Dist(P.Local(FootBones[1]), RestFeet[1]) < 1.0);

		// Round and round, at a stroll and at a spin, both ways.
		for (const float Rate : { 90.f, -90.f, 300.f, -300.f })
		{
			int32 Steps[2] = { 0, 0 };
			bool bUp[2] = { false, false };
			double WorstSlide = 0.0, WorstHead = 0.0, WorstGround = 0.0;
			FVector Last[2] = { P.Bone(FootBones[0]), P.Bone(FootBones[1]) };
			for (int32 Frame = 0; Frame < 240; ++Frame)
			{
				P.Turn(Rate / 60.f);
				for (int32 Foot = 0; Foot < 2; ++Foot)
				{
					const FVector Now = P.Bone(FootBones[Foot]);
					const float Lift = P.Body->GetTurnLift(Foot);
					const bool bNowUp = Lift > 0.01f;
					Steps[Foot] += bNowUp && !bUp[Foot];
					if (!bNowUp && !bUp[Foot])
					{
						WorstSlide = FMath::Max(WorstSlide, FVector::Dist(Now, Last[Foot]));
					}
					WorstGround = FMath::Max(WorstGround, FMath::Abs(P.Local(FootBones[Foot]).Z - RestFeet[Foot].Z - Lift));
					bUp[Foot] = bNowUp;
					Last[Foot] = Now;
				}
				WorstHead = FMath::Max(WorstHead, FVector::Dist(P.Local(TEXT("head")), Head));
			}
			AddInfo(FString::Printf(TEXT("TURN %s at %.0f deg/s: %d left and %d right steps, a planted foot slid up to %.2f cm a frame, feet off their height by %.2f, head moved %.2f"),
				Stance, Rate, Steps[0], Steps[1], WorstSlide, WorstGround, WorstHead));
			TestTrue(TEXT("Both feet step"), Steps[0] >= 3 && Steps[1] >= 3);
			TestTrue(TEXT("A foot on the ground doesn't slide"), WorstSlide < 1.0);
			TestTrue(TEXT("The legs reach the ground"), WorstGround < 1.5);
			TestTrue(TEXT("The head stays where shots expect it"), WorstHead < 0.5);
		}
		P.Test.Run(2.f);

		// A flick right round.
		P.Turn(170.f);
		TestTrue(TEXT("The feet are dragged along"), FMath::Abs(FMath::FindDeltaAngleDegrees(P.Body->GetHeading(),
			(P.Bone(TEXT("ball_l")) - P.Bone(FootBones[0])).Rotation().Yaw)) < 120.0);
		P.Test.Run(2.f);
		TestTrue(TEXT("And end up in the stance"), FVector::Dist(P.Local(FootBones[0]), RestFeet[0]) < 1.0 && FVector::Dist(P.Local(FootBones[1]), RestFeet[1]) < 1.0);
	}

	// Setting off mid-turn goes back to the running animation: as another who never turned.
	FPlayer Turned, Straight;
	for (int32 Frame = 0; Frame < 35; ++Frame)
	{
		Turned.Turn(1.f);
		Straight.Turn(0.f);
	}
	for (int32 Frame = 0; Frame < 45; ++Frame)
	{
		for (FPlayer* P : { &Turned, &Straight })
		{
			P->Player->AddMovementInput(P->Player->GetActorForwardVector());
			P->Test.Run(1.f / 60.f);
		}
	}
	TestTrue(TEXT("Running legs are the animation's"), FVector::Dist(Turned.Local(FootBones[0]), Straight.Local(FootBones[0])) < 1.5);
	return true;
}

#endif

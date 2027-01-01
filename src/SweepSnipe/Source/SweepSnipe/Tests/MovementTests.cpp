// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeGameState.h"
#include "Misc/AutomationTest.h"
#include "Player/SweepSnipeCharacter.h"
#include "Player/SweepSnipeMovementComponent.h"
#include "Settings/SweepSnipeSettings.h"
#include "Tests/TestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SweepSnipeMovementTests
{
	constexpr float Frame = 1.f / 60.f;

	struct FRunner
	{
		SweepSnipeTests::FTestWorld Test;
		ASweepSnipeCharacter* Player;
		USweepSnipeMovementComponent* Movement;

		explicit FRunner(bool bStock = false)
		{
			if (bStock)
			{
				ASweepSnipeGameState* State = Test.World->SpawnActor<ASweepSnipeGameState>();
				Test.World->SetGameState(State);
				State->SetStockMovement(true);
			}
			Player = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, 0, 91), FRotator::ZeroRotator);
			Movement = CastChecked<USweepSnipeMovementComponent>(Player->GetCharacterMovement());
			Movement->bRunPhysicsWithNoController = true;
			Movement->SetMovementMode(MOVE_Walking);
			Test.Run(0.5f);
		}

		void Step(const FVector& Input)
		{
			Player->AddMovementInput(Input);
			Test.World->Tick(LEVELTICK_All, Frame);
			++GFrameCounter;
		}

		/** Seconds until moving at Velocity, give or take 1 cm/s, with the keys held this way. */
		float TimeTo(const FVector& Input, const FVector& Velocity)
		{
			float Seconds = 0.f;
			while (!Movement->Velocity.Equals(Velocity, 1.0) && Seconds < 3.f)
			{
				Step(Input);
				Seconds += Frame;
			}
			return Seconds;
		}
	};
}

using namespace SweepSnipeMovementTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeInertiaTest, "SweepSnipe.Movement.Inertia", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeInertiaTest::RunTest(const FString& Parameters)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const FVector Right = FVector::RightVector;
	const float Slack = 1.5f * Frame;
	for (const bool bCrouched : { false, true })
	{
		FRunner Runner;
		if (bCrouched)
		{
			Runner.Player->Crouch();
			Runner.Test.Run(0.2f);
		}
		const float Speed = Runner.Movement->GetMaxSpeed();
		const float Acceleration = Settings.WuToCm(bCrouched ? Settings.CrouchedAccelerationWU : Settings.GroundAccelerationWU);
		const float Start = Runner.TimeTo(Right, Right * Speed);
		const float Reversal = Runner.TimeTo(-Right, -Right * Speed);
		const FVector From = Runner.Player->GetActorLocation();
		const float Stop = Runner.TimeTo(FVector::ZeroVector, FVector::ZeroVector);
		const float Slide = float(FVector::Dist2D(From, Runner.Player->GetActorLocation()));
		AddInfo(FString::Printf(TEXT("MOVE %s: start %.2f s, reversal %.2f s, stop %.2f s in %.0f cm"), bCrouched ? TEXT("crouched") : TEXT("standing"), Start, Reversal, Stop, Slide));
		TestEqual(TEXT("Starting"), Start, Speed / Acceleration, Slack);
		TestEqual(TEXT("Turning round"), Reversal, 2.f * Speed / Acceleration, Slack);
		TestEqual(TEXT("Stopping"), Stop, Speed / Acceleration, Slack);
		TestEqual(TEXT("Sliding"), Slide, Runner.Movement->GetStoppingDistance(Speed), Speed * Frame);
	}
	{
		// Crouching at a run doesn't make for a long slide.
		FRunner Runner;
		const float RunSpeed = Runner.Movement->GetMaxSpeed();
		Runner.TimeTo(Right, Right * RunSpeed);
		Runner.Player->Crouch();
		const float Seconds = Runner.TimeTo(Right, Right * Runner.Movement->MaxWalkSpeedCrouched);
		TestEqual(TEXT("Down to a crouched walk"), Seconds, (RunSpeed - Runner.Movement->MaxWalkSpeedCrouched) / Settings.WuToCm(Settings.GroundAccelerationWU), 2.f * Slack);
	}
	{
		// In the air, none of this applies, so a jump keeps its speed.
		FRunner Runner;
		const float Speed = Runner.Movement->GetMaxSpeed();
		Runner.TimeTo(Right, Right * Speed);
		Runner.Player->Jump();
		for (int32 Index = 0; Index < 20; ++Index)
		{
			Runner.Step(Index < 2 ? Right : FVector::ZeroVector);
		}
		TestTrue(TEXT("In the air"), Runner.Movement->IsFalling());
		TestEqual(TEXT("A jump keeps its speed"), float(Runner.Movement->Velocity.Size2D()), Speed, 1.f);
	}
	{
		// As after landing from a vent's throw.
		FRunner Runner;
		Runner.Movement->Velocity = Right * 1500.0;
		const FVector From = Runner.Player->GetActorLocation();
		Runner.TimeTo(FVector::ZeroVector, FVector::ZeroVector);
		const double Slide = FVector::Dist2D(From, Runner.Player->GetActorLocation());
		AddInfo(FString::Printf(TEXT("MOVE from 1500 cm/s: stops in %.0f cm"), Slide));
		TestTrue(TEXT("Landing fast isn't a long slide"), Slide < 160.0);
	}
	{
		FRunner Runner(true);
		const float Speed = Runner.Movement->GetMaxSpeed();
		Runner.TimeTo(Right, Right * Speed);
		const float Stop = Runner.TimeTo(FVector::ZeroVector, FVector::ZeroVector);
		AddInfo(FString::Printf(TEXT("MOVE stock: stop %.2f s"), Stop));
		TestTrue(TEXT("The switch brings the engine's movement back"), Stop < 0.15f);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

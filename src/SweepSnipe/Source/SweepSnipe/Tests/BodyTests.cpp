// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/DamageSectionsComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/AutomationTest.h"
#include "Player/SweepSnipeCharacter.h"
#include "Tests/TestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SweepSnipeBodyTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** How high the parts that shots hit reach above the feet, without the arms. */
	double HitboxTop(const ASweepSnipeCharacter& Character)
	{
		TArray<SweepSnipe::Ballistics::FSectionCapsule> Capsules;
		Character.FindComponentByClass<UDamageSectionsComponent>()->GetCurrentCapsules(0, Capsules);
		double Top = -UE_BIG_NUMBER;
		for (const SweepSnipe::Ballistics::FSectionCapsule& Capsule : Capsules)
		{
			if (Capsule.Type != EDamageSection::Limb)
			{
				Top = FMath::Max(Top, FMath::Max(Capsule.A.Z, Capsule.B.Z) + Capsule.Radius);
			}
		}
		return Top - (Character.GetActorLocation().Z - Character.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	}
}

using namespace SweepSnipeBodyTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeHitboxHeightTest, "SweepSnipe.Combat.HitboxHeight", TestFlags)
bool FSweepSnipeHitboxHeightTest::RunTest(const FString& Parameters)
{
	SweepSnipeTests::FTestWorld Test;
	ASweepSnipeCharacter* Player = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, 0, 91), FRotator::ZeroRotator);
	Player->GetCharacterMovement()->bRunPhysicsWithNoController = true;
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking); // Usually set on possession.
	Test.Run(0.5f);
	auto EyeBelowTop = [Player]() // How much of the head shows over cover the player can only just see over.
	{
		return HitboxTop(*Player) - (Player->GetPawnViewLocation().Z - Player->GetActorLocation().Z + Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	};
	const double Standing = HitboxTop(*Player);
	const double StandingGap = EyeBelowTop();
	TestTrue(TEXT("Standing height"), Standing > 170.0 && Standing < 190.0);

	Player->Crouch();
	Test.Run(0.4f);
	TestTrue(TEXT("Crouched"), Player->bIsCrouched);
	TestTrue(TEXT("Down soon after crouching"), HitboxTop(*Player) < 120.0);
	Test.Run(1.f);
	const double Crouched = HitboxTop(*Player);
	TestTrue(TEXT("Crouched height"), Crouched > 100.0 && Crouched < 120.0);
	TestTrue(TEXT("The eye is as far below the top of the head as when standing"), FMath::IsNearlyEqual(EyeBelowTop(), StandingGap, 3.0));

	for (const FVector& Direction : { FVector::ForwardVector, -FVector::ForwardVector, FVector::RightVector, -FVector::RightVector })
	{
		double Lowest = UE_BIG_NUMBER;
		double Highest = -UE_BIG_NUMBER;
		double FootLowest = UE_BIG_NUMBER;
		for (int32 Frame = 0; Frame < 90; ++Frame)
		{
			Player->AddMovementInput(Direction);
			Test.Run(1.f / 60.f);
			const double Top = HitboxTop(*Player);
			Lowest = FMath::Min(Lowest, Top);
			Highest = FMath::Max(Highest, Top);
			FootLowest = FMath::Min(FootLowest, Player->GetMesh()->GetSocketLocation(TEXT("foot_l")).Z);
		}
		AddInfo(FString::Printf(TEXT("Crouched, moving %s at %.0f cm/s: %.0f to %.0f cm tall, still %.0f, ankle down to %.0f"), *Direction.ToCompactString(),
			Player->GetVelocity().Size2D(), Lowest, Highest, Crouched, FootLowest));
		TestTrue(TEXT("It moves"), Player->GetVelocity().Size2D() > 50.0);
		TestTrue(TEXT("No taller moving than still"), Highest < Crouched + 2.0);
		TestTrue(TEXT("Nor much shorter"), Lowest > Crouched - 15.0);
		TestTrue(TEXT("Feet stay on the ground"), FootLowest > 0.0);
	}

	// A ceiling 92 cm up: the capsule fits under it, the eye has to duck.
	const double Eye = Player->GetPawnViewLocation().Z;
	const FVector Outside = Player->GetActorLocation();
	Test.Box(FVector(2000, 0, 142), FVector(3, 3, 1));
	Player->SetActorLocation(FVector(2000, 0, Outside.Z));
	Test.Run(0.1f);
	TestTrue(TEXT("The eye ducks under a low ceiling"), Player->GetPawnViewLocation().Z < 92.0 - 10.0);
	Player->SetActorLocation(Outside);
	Test.Run(1.f);
	TestTrue(TEXT("And comes back up"), FMath::IsNearlyEqual(Player->GetPawnViewLocation().Z, Eye, 0.5));

	Player->UnCrouch();
	Test.Run(1.5f);
	TestTrue(TEXT("Back to standing height"), FMath::IsNearlyEqual(HitboxTop(*Player), Standing, 5.0));
	return true;
}

#endif

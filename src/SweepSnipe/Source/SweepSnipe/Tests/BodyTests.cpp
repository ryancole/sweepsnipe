// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/DamageSectionsComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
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
	TestTrue(TEXT("So does the head"), HitboxTop(*Player) < 92.0 && HitboxTop(*Player) > 80.0);
	TestTrue(TEXT("Hips off the ground"), Player->GetMesh()->GetSocketLocation(TEXT("pelvis")).Z > 20.0);
	Player->SetActorLocation(Outside);
	Test.Run(1.f);
	TestTrue(TEXT("And comes back up"), FMath::IsNearlyEqual(Player->GetPawnViewLocation().Z, Eye, 0.5) && FMath::IsNearlyEqual(HitboxTop(*Player), Crouched, 2.0));

	Player->UnCrouch();
	Test.Run(1.5f);
	TestTrue(TEXT("Back to standing height"), FMath::IsNearlyEqual(HitboxTop(*Player), Standing, 5.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeBodyAimTest, "SweepSnipe.Combat.BodyAim", TestFlags)
bool FSweepSnipeBodyAimTest::RunTest(const FString& Parameters)
{
	SweepSnipeTests::FTestWorld Test;
	ASweepSnipeCharacter* Player = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, 0, 91), FRotator::ZeroRotator);
	Player->GetCharacterMovement()->bRunPhysicsWithNoController = true;
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	TArray<USceneComponent*> Parts;
	Player->GetComponents(Parts);
	USceneComponent* const* Rifle = Parts.FindByPredicate([](const USceneComponent* Part) { return Part->GetName() == TEXT("WorldRifle"); });
	if (!TestNotNull(TEXT("Rifle"), Rifle))
	{
		return false;
	}

	auto OnRifle = [Player, Rifle](const TCHAR* Bone) { return (*Rifle)->GetComponentTransform().InverseTransformPosition(Player->GetMesh()->GetSocketLocation(Bone)); };
	Test.Run(0.5f);
	const FVector LeftHand = OnRifle(TEXT("hand_l"));
	const FVector RightHand = OnRifle(TEXT("hand_r"));
	const double Pad = CastChecked<UStaticMeshComponent>(*Rifle)->GetStaticMesh()->GetBoundingBox().Min.X; // The back of the stock.
	for (const bool bCrouched : { false, true })
	{
		bCrouched ? Player->Crouch() : Player->UnCrouch();
		for (const FVector& Move : { FVector::ZeroVector, FVector::ForwardVector, FVector::RightVector, -FVector::RightVector })
		{
			for (const float Pitch : { -70.f, -30.f, 0.f, 30.f, 70.f })
			{
				Player->SetActorLocation(FVector(0, 0, Player->GetActorLocation().Z));
				Player->SetRemoteViewPitch(Pitch); // As it reaches other clients.
				double WorstPitch = 0.0, WorstYaw = 0.0, WorstLeft = 0.0, WorstRight = 0.0;
				double PadNearest = UE_BIG_NUMBER, PadAway = 0.0;
				for (int32 Frame = 0; Frame < 60; ++Frame)
				{
					Player->AddMovementInput(Move);
					Test.Run(1.f / 60.f);
					if (Frame >= 30)
					{
						const FRotator Barrel = (*Rifle)->GetForwardVector().Rotation();
						WorstPitch = FMath::Max(WorstPitch, FMath::Abs(Barrel.Pitch - Pitch));
						WorstYaw = FMath::Max(WorstYaw, FMath::Abs(Barrel.Yaw));
						WorstLeft = FMath::Max(WorstLeft, FVector::Dist(LeftHand, OnRifle(TEXT("hand_l"))));
						WorstRight = FMath::Max(WorstRight, FVector::Dist(RightHand, OnRifle(TEXT("hand_r"))));
						const FVector FromShoulder = (*Rifle)->GetComponentTransform().TransformPosition(FVector(Pad, 0, 0)) - Player->GetMesh()->GetSocketLocation(TEXT("upperarm_r"));
						PadNearest = FMath::Min(PadNearest, FromShoulder.X); // It faces +X.
						PadAway = FMath::Max(PadAway, FromShoulder.Size());
					}
				}
				AddInfo(FString::Printf(TEXT("AIM %s moving %s aim %.0f: barrel off by %.1f pitch %.1f yaw, hands off by %.1f left %.1f right, stock at least %.1f ahead of the shoulder and up to %.1f from it"),
					bCrouched ? TEXT("crouched") : TEXT("standing"), *Move.ToCompactString(), Pitch, WorstPitch, WorstYaw, WorstLeft, WorstRight, PadNearest, PadAway));
				TestTrue(TEXT("The rifle points where the player looks"), WorstPitch < 3.0 && WorstYaw < 3.0 / FMath::Cos(FMath::DegreesToRadians(Pitch)));
				TestTrue(TEXT("Both hands stay on it"), WorstLeft < 3.0 && WorstRight < 3.0);
				TestTrue(TEXT("The stock rests on the front of the shoulder, not through it"), PadNearest > 0.0 && (FMath::Abs(Pitch) > 45.f || PadAway < 16.0));
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeForeEndGripTest, "SweepSnipe.Combat.ForeEndGrip", TestFlags)
bool FSweepSnipeForeEndGripTest::RunTest(const FString& Parameters)
{
	// The handguard's flat sides and bottom (scripts/blender/create_rifle.py), in the rifle's space.
	constexpr double HalfWidth = 2.62, Bottom = 0.35, Top = 8.4;
	SweepSnipeTests::FTestWorld Test;
	ASweepSnipeCharacter* Player = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, 0, 91), FRotator::ZeroRotator);
	Test.Run(0.5f);
	auto OnRifle = [Player](const TCHAR* Bone) { return Player->GetWorldRifle()->GetComponentTransform().InverseTransformPosition(Player->GetMesh()->GetSocketLocation(Bone)); };
	for (const TCHAR* Bone : { TEXT("index_03_l"), TEXT("middle_03_l"), TEXT("ring_03_l"), TEXT("pinky_03_l") })
	{
		const FVector Joint = OnRifle(Bone);
		AddInfo(FString::Printf(TEXT("GRIP %s %s"), Bone, *Joint.ToCompactString()));
		TestTrue(TEXT("The fingers are up the right side, against it"), Joint.Y > HalfWidth && Joint.Y < HalfWidth + 2.5 && Joint.Z > Bottom && Joint.Z < Top);
	}
	const FVector Thumb = OnRifle(TEXT("thumb_03_l"));
	TestTrue(TEXT("The thumb is along the left side, against it"), Thumb.Y < -HalfWidth && Thumb.Y > -HalfWidth - 3.5 && Thumb.Z > Bottom && Thumb.Z < Top);
	const FVector Palm = (OnRifle(TEXT("middle_metacarpal_l")) + OnRifle(TEXT("middle_01_l"))) * 0.5;
	TestTrue(TEXT("The palm is right under it"), FMath::Abs(Palm.Y) < HalfWidth && Palm.Z < Bottom - 1.0 && Palm.Z > Bottom - 3.0);
	return true;
}

#endif

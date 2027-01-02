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
#include "Weapons/SniperRifleComponent.h"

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeAirCrouchTest, "SweepSnipe.Combat.AirCrouch", TestFlags)
bool FSweepSnipeAirCrouchTest::RunTest(const FString& Parameters)
{
	SweepSnipeTests::FTestWorld Test;
	ASweepSnipeCharacter* Player = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, 0, 91), FRotator::ZeroRotator);
	UCharacterMovementComponent* Movement = Player->GetCharacterMovement();
	Movement->bRunPhysicsWithNoController = true;
	Movement->SetMovementMode(MOVE_Walking);
	Test.Run(0.5f);
	auto Bone = [Player](const TCHAR* Name) { return Player->GetMesh()->GetSocketTransform(Name, RTS_Component).GetLocation(); };
	auto EyeZ = [Player]() { return Player->GetPawnViewLocation().Z; };

	// High enough up to stay there for a while.
	Player->SetActorLocation(FVector(0, 0, 3000));
	Movement->SetMovementMode(MOVE_Falling);
	Movement->GravityScale = 0.f;
	Movement->Velocity = FVector::ZeroVector;
	Test.Run(0.5f);
	const double EyeBefore = EyeZ();
	auto FeetZ = [Player, Movement]() { return Movement->GetActorFeetLocation().Z; };
	const double FeetBefore = FeetZ();
	Player->GetMesh()->GlobalAnimRateScale = 0.f; // So that only crouching moves the body.
	Test.Run(0.1f);
	auto BoneZ = [Player](const TCHAR* Name) { return Player->GetMesh()->GetSocketLocation(Name).Z; };
	const double HeadBefore = BoneZ(TEXT("head"));
	// Runs, and says how far the eye and the head got from where they were, and the furthest a foot went in a frame.
	auto Watch = [&](const TCHAR* What)
	{
		double Eye = 0.0, Head = 0.0, FootStep = 0.0;
		double Foot = BoneZ(TEXT("foot_l"));
		for (int32 Frame = 0; Frame < 30; ++Frame)
		{
			Movement->Velocity = FVector(0, 0, 0.01); // The engine doesn't update a body that hasn't moved.
			Test.Run(1.f / 60.f);
			Eye = FMath::Max(Eye, FMath::Abs(EyeZ() - EyeBefore));
			Head = FMath::Max(Head, FMath::Abs(BoneZ(TEXT("head")) - HeadBefore));
			FootStep = FMath::Max(FootStep, FMath::Abs(BoneZ(TEXT("foot_l")) - Foot));
			Foot = BoneZ(TEXT("foot_l"));
		}
		AddInfo(FString::Printf(TEXT("AIR %s: the eye moved up to %.1f cm, the head %.1f, a foot %.1f in a frame; feet now %.0f up"), What, Eye, Head, FootStep, FeetZ() - FeetBefore));
		TestTrue(TEXT("The eye stays put"), Eye < 0.5);
		TestTrue(TEXT("So does the head"), Head < 1.0);
		TestTrue(TEXT("The legs move smoothly"), FootStep < 12.0);
	};
	Player->Crouch();
	Watch(TEXT("crouching"));
	TestTrue(TEXT("The feet came up"), FeetZ() - FeetBefore > 60.0);
	Player->UnCrouch();
	Watch(TEXT("standing up"));
	TestTrue(TEXT("And went back down"), !Player->bIsCrouched && FMath::IsNearlyEqual(FeetZ(), FeetBefore, 0.5));
	Player->Crouch();
	Watch(TEXT("crouching again"));
	Player->GetMesh()->GlobalAnimRateScale = 1.f;
	TestTrue(TEXT("Crouched in the air"), Player->bIsCrouched && Movement->IsFalling());

	// Through the whole falling animation.
	for (const TCHAR* Side : { TEXT("l"), TEXT("r") })
	{
		double KneeLowest = UE_BIG_NUMBER, KneeHighest = -UE_BIG_NUMBER, KneeNearest = UE_BIG_NUMBER, AnkleHighest = -UE_BIG_NUMBER, AnkleLowest = UE_BIG_NUMBER, ToHigh = UE_BIG_NUMBER;
		for (int32 Frame = 0; Frame < 120; ++Frame)
		{
			Test.Run(1.f / 60.f);
			const FVector Hip = Bone(*FString::Printf(TEXT("thigh_%s"), Side));
			const FVector Knee = Bone(*FString::Printf(TEXT("calf_%s"), Side));
			const FVector Ankle = Bone(*FString::Printf(TEXT("foot_%s"), Side));
			KneeLowest = FMath::Min(KneeLowest, Knee.Z - Hip.Z);
			KneeHighest = FMath::Max(KneeHighest, Knee.Z - Hip.Z);
			KneeNearest = FMath::Min(KneeNearest, Knee.Y - Hip.Y);
			ToHigh = FMath::Min(ToHigh, Bone(TEXT("spine_05")).Z - Knee.Z);
			AnkleHighest = FMath::Max(AnkleHighest, Ankle.Z - Hip.Z);
			AnkleLowest = FMath::Min(AnkleLowest, Ankle.Z);
		}
		AddInfo(FString::Printf(TEXT("AIR leg %s: knee %.0f to %.0f cm above the hip, at least %.0f in front and %.0f below the top of the chest; ankle %.0f from the hip's height, %.0f above the ground's"),
			Side, KneeLowest, KneeHighest, KneeNearest, ToHigh, AnkleHighest, AnkleLowest));
		TestTrue(TEXT("The thighs come up"), KneeLowest > 0.0);
		TestTrue(TEXT("But not into the chest"), KneeHighest < 28.0 && KneeNearest > 30.0);
		TestTrue(TEXT("The shins hang"), AnkleHighest < -10.0);
		TestTrue(TEXT("The feet clear what a standing player's would"), AnkleLowest > 0.0);
	}
	// The falling animation is a little taller than the stance, and the head stays where that has it.
	const double CrouchedTop = HitboxTop(*Player);
	AddInfo(FString::Printf(TEXT("AIR %.1f cm tall crouched"), CrouchedTop));
	TestTrue(TEXT("About as tall as crouched on the ground"), CrouchedTop > 110.0 && CrouchedTop < 127.0);

	// Landed, the feet are where the crouch has them.
	Movement->GravityScale = 1.f;
	Player->SetActorLocation(FVector(0, 0, 60));
	Test.Run(1.f);
	TestTrue(TEXT("Landed"), Movement->IsMovingOnGround() && Player->bIsCrouched);
	const FVector Landed = Bone(TEXT("foot_l"));
	TestTrue(TEXT("The eye is at its crouched height"), FMath::IsNearlyEqual(EyeZ() - FeetZ(), 95.0, 1.0));
	Player->UnCrouch();
	Test.Run(1.f);
	Player->Crouch();
	Test.Run(2.f);
	TestTrue(TEXT("The tuck is gone on the ground"), FVector::Dist(Bone(TEXT("foot_l")), Landed) < 3.0);

	// Standing up just over the ground, there's no room for the legs: the eye rises, without a jump.
	Movement->SetMovementMode(MOVE_Falling);
	Movement->GravityScale = 0.f;
	Movement->Velocity = FVector::ZeroVector;
	Player->SetActorLocation(FVector(0, 0, 60));
	Test.Run(0.2f);
	double Last = EyeZ(), LastHead = BoneZ(TEXT("head")), EyeStep = 0.0, HeadStep = 0.0;
	Player->UnCrouch();
	for (int32 Frame = 0; Frame < 30; ++Frame)
	{
		Test.Run(1.f / 60.f);
		EyeStep = FMath::Max(EyeStep, FMath::Abs(EyeZ() - Last));
		HeadStep = FMath::Max(HeadStep, FMath::Abs(BoneZ(TEXT("head")) - LastHead));
		Last = EyeZ();
		LastHead = BoneZ(TEXT("head"));
	}
	AddInfo(FString::Printf(TEXT("AIR standing up over the ground: up to %.1f cm a frame for the eye, %.1f for the head"), EyeStep, HeadStep));
	TestTrue(TEXT("Stood up"), !Player->bIsCrouched && FeetZ() > -1.0);
	TestTrue(TEXT("No jump in the view"), EyeStep < 15.0);

	// Two jump, and one crouches on the way up and stands on the way down: their heads go the same way.
	ASweepSnipeCharacter* Jumpers[2];
	for (int32 Index = 0; Index < 2; ++Index)
	{
		Jumpers[Index] = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(1000, 1000 * Index, 91), FRotator::ZeroRotator);
		Jumpers[Index]->GetCharacterMovement()->bRunPhysicsWithNoController = true;
		Jumpers[Index]->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	}
	Test.Run(0.5f);
	for (ASweepSnipeCharacter* Jumper : Jumpers)
	{
		Jumper->GetCharacterMovement()->DoJump(false, 1.f / 60.f);
	}
	auto HeadZ = [](const ASweepSnipeCharacter* Of) { return Of->GetHeadCenter().Z; };
	double EyeApart = 0.0, HeadApart = 0.0, FeetApart = 0.0;
	int32 Frames = 0;
	for (; Frames < 120; ++Frames)
	{
		if (Frames == 9)
		{
			Jumpers[0]->Crouch();
		}
		if (Jumpers[0]->bIsCrouched && Jumpers[0]->GetVelocity().Z < -50.0)
		{
			Jumpers[0]->UnCrouch();
		}
		Test.Run(1.f / 60.f);
		if (!Jumpers[0]->GetCharacterMovement()->IsFalling() || !Jumpers[1]->GetCharacterMovement()->IsFalling())
		{
			break;
		}
		EyeApart = FMath::Max(EyeApart, FMath::Abs(Jumpers[0]->GetPawnViewLocation().Z - Jumpers[1]->GetPawnViewLocation().Z));
		HeadApart = FMath::Max(HeadApart, FMath::Abs(HeadZ(Jumpers[0]) - HeadZ(Jumpers[1])));
		FeetApart = FMath::Max(FeetApart, Jumpers[0]->GetCharacterMovement()->GetActorFeetLocation().Z - Jumpers[1]->GetCharacterMovement()->GetActorFeetLocation().Z);
	}
	AddInfo(FString::Printf(TEXT("AIR in a jump of %d frames, crouching moved the eye by up to %.1f cm, the head %.1f and the feet %.0f"), Frames, EyeApart, HeadApart, FeetApart));
	TestTrue(TEXT("It was a jump, and a crouch in it"), Frames > 20 && FeetApart > 60.0);
	TestTrue(TEXT("The view goes as in any jump"), EyeApart < 1.0);
	TestTrue(TEXT("So does the head"), HeadApart < 2.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeLandingTest, "SweepSnipe.Combat.Landing", TestFlags)
bool FSweepSnipeLandingTest::RunTest(const FString& Parameters)
{
	for (const bool bFar : { false, true })
	{
		SweepSnipeTests::FTestWorld Test;
		ASweepSnipeCharacter* Player = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, 0, 91), FRotator::ZeroRotator);
		UCharacterMovementComponent* Movement = Player->GetCharacterMovement();
		Movement->bRunPhysicsWithNoController = true;
		Movement->SetMovementMode(MOVE_Walking);
		Test.Run(1.f);
		const TCHAR* const Names[] = { TEXT("foot_l"), TEXT("foot_r"), TEXT("calf_l"), TEXT("calf_r"), TEXT("pelvis"), TEXT("head") };
		constexpr int32 Num = UE_ARRAY_COUNT(Names);
		constexpr int32 Pelvis = 4, Head = 5;
		auto Bone = [&](int32 Index) { return Player->GetMesh()->GetSocketTransform(Names[Index], RTS_Component).GetLocation(); };
		FVector Rest[Num], Last[Num];
		for (int32 Index = 0; Index < Num; ++Index)
		{
			Rest[Index] = Bone(Index);
		}
		if (bFar)
		{
			Player->SetActorLocation(FVector(0, 0, 600));
			Movement->SetMovementMode(MOVE_Falling);
		}
		else
		{
			Movement->DoJump(false, 1.f / 60.f);
		}
		int32 Frames = 0;
		double Takeoff[Num] = {};
		do
		{
			for (int32 Index = 0; Index < Num; ++Index)
			{
				const FVector Now = Bone(Index);
				Takeoff[Index] = FMath::Max(Takeoff[Index], Frames > 0 ? FVector::Dist(Now, Last[Index]) : 0.0);
				Last[Index] = Now;
			}
			Test.Run(1.f / 60.f);
		}
		while (Movement->IsFalling() && ++Frames < 200);

		double Snap[Num], Step[Num] = {};
		for (int32 Index = 0; Index < Num; ++Index)
		{
			Snap[Index] = FVector::Dist(Last[Index], Rest[Index]); // All in one frame, without any easing.
		}
		double Dip = 0.0, FeetLowest = 0.0, FeetLate = 0.0;
		for (int32 Frame = 0; Frame < 40; ++Frame)
		{
			for (int32 Index = 0; Index < Num; ++Index)
			{
				const FVector Now = Bone(Index);
				Step[Index] = FMath::Max(Step[Index], FVector::Dist(Now, Last[Index]));
				Last[Index] = Now;
				if (Index < 2)
				{
					FeetLowest = FMath::Min(FeetLowest, Now.Z - Rest[Index].Z);
					FeetLate = Frame >= 5 ? FMath::Max(FeetLate, FMath::Abs(Now.Z - Rest[Index].Z)) : 0.0;
				}
			}
			Dip = FMath::Max(Dip, Rest[Pelvis].Z - Last[Pelvis].Z);
			Test.Run(1.f / 60.f);
		}
		for (int32 Index = 0; Index < Num; ++Index)
		{
			AddInfo(FString::Printf(TEXT("LAND %s %s: %.1f cm from the fall to the stance, at most %.1f in a frame, and %.1f leaving the ground"), bFar ? TEXT("far") : TEXT("jump"), Names[Index], Snap[Index], Step[Index], Takeoff[Index]));
			TestTrue(TEXT("Nor leaving the ground"), Takeoff[Index] < FMath::Max(0.45 * Snap[Index], 5.0));
			TestTrue(TEXT("Nothing snaps"), Step[Index] < FMath::Max(0.45 * Snap[Index], 5.0));
			TestTrue(TEXT("It ends up in the stance"), FVector::Dist(Last[Index], Rest[Index]) < 1.5);
		}
		AddInfo(FString::Printf(TEXT("LAND %s: the hips dip %.1f cm, the feet go %.1f below the ground, and are %.1f off it once down"), bFar ? TEXT("far") : TEXT("jump"), Dip, -FeetLowest, FeetLate));
		TestTrue(TEXT("The knees give"), Dip > 3.0 && Dip < 12.0);
		TestTrue(TEXT("The feet stay on the ground"), FeetLowest > -4.0 && FeetLate < 1.0);
		TestTrue(TEXT("The head hardly moves"), Step[Head] < 3.0 && Takeoff[Head] < 3.0);

		// Jumping again before the knees are back.
		double Again = 0.0;
		for (int32 Jump = 0; Jump < 2; ++Jump)
		{
			Movement->DoJump(false, 1.f / 60.f);
			for (int32 Frame = 0; Frame < 200 && (Frame < 5 || Movement->IsFalling()); ++Frame)
			{
				const FVector Before = Bone(0);
				Test.Run(1.f / 60.f);
				Again = FMath::Max(Again, FVector::Dist(Bone(0), Before));
			}
			Test.Run(0.05f);
		}
		AddInfo(FString::Printf(TEXT("LAND hopping: a foot moves at most %.1f cm in a frame"), Again));
		TestTrue(TEXT("Nor hopping"), Again < 20.0);
	}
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
	for (const int32 Case : { 0, 1, 2, 3 })
	{
		const bool bCrouched = (Case & 1) != 0;
		const bool bScoped = Case >= 2;
		bCrouched ? Player->Crouch() : Player->UnCrouch();
		if (bScoped != Player->GetRifle()->IsScoped())
		{
			Player->GetRifle()->CycleZoom();
		}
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
				AddInfo(FString::Printf(TEXT("AIM %s %s moving %s aim %.0f: barrel off by %.1f pitch %.1f yaw, hands off by %.1f left %.1f right, stock at least %.1f ahead of the shoulder and up to %.1f from it"),
					bScoped ? TEXT("scoped") : TEXT("carried"), bCrouched ? TEXT("crouched") : TEXT("standing"), *Move.ToCompactString(), Pitch, WorstPitch, WorstYaw, WorstLeft, WorstRight, PadNearest, PadAway));
				TestTrue(TEXT("The rifle points where the player looks"), WorstPitch < 3.0 && WorstYaw < 3.0 / FMath::Cos(FMath::DegreesToRadians(Pitch)));
				TestTrue(TEXT("Both hands stay on it"), WorstLeft < 3.0 && WorstRight < 3.0);
				TestTrue(TEXT("The stock rests on the front of the shoulder, not through it"), !bScoped || (PadNearest > 0.0 && (FMath::Abs(Pitch) > 45.f || PadAway < 16.0)));
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeCarryTest, "SweepSnipe.Combat.BodyCarry", TestFlags)
bool FSweepSnipeCarryTest::RunTest(const FString& Parameters)
{
	SweepSnipeTests::FTestWorld Test;
	ASweepSnipeCharacter* Player = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, 0, 91), FRotator::ZeroRotator);
	Test.Run(0.5f);
	// The bone's X runs up through the head.
	auto HeadLeans = [Player]() { return FMath::RadiansToDegrees(FMath::Acos(Player->GetMesh()->GetSocketTransform(TEXT("head")).GetUnitAxis(EAxis::X).Z)); };
	auto BelowEye = [Player]() { return Player->GetPawnViewLocation().Z - Player->GetWorldRifle()->GetComponentLocation().Z; };
	const double Carried = BelowEye();
	const double Upright = HeadLeans();
	const double TopUpright = HitboxTop(*Player);
	const FVector HeadBefore = Player->GetHeadCenter();

	Player->GetRifle()->CycleZoom();
	double Last = Carried, Jump = 0.0, HeadJump = 0.0;
	FVector LastHead = HeadBefore;
	for (int32 Frame = 0; Frame < 18; ++Frame)
	{
		Test.Run(1.f / 60.f);
		Jump = FMath::Max(Jump, FMath::Abs(BelowEye() - Last));
		HeadJump = FMath::Max(HeadJump, FVector::Dist(Player->GetHeadCenter(), LastHead));
		LastHead = Player->GetHeadCenter();
		Last = BelowEye();
	}
	AddInfo(FString::Printf(TEXT("CARRY %.1f cm below the eye, %.1f in the scope, at most %.1f a frame; head leans %.1f, then %.1f degrees, moves %s, at most %.1f a frame, and reaches %.1f, then %.1f cm"),
		Carried, Last, Jump, Upright, HeadLeans(), *(LastHead - HeadBefore).ToCompactString(), HeadJump, TopUpright, HitboxTop(*Player)));
	TestTrue(TEXT("At the chest out of the scope"), Carried - Last > 15.0);
	TestTrue(TEXT("It comes up smoothly"), Jump < 5.0);
	TestTrue(TEXT("The head is upright until it bends to the scope"), Upright < 12.0 && HeadLeans() > Upright + 5.0);
	TestTrue(TEXT("Smoothly too, as others aim at it"), HeadJump < 2.0);
	TestTrue(TEXT("No taller for it"), FMath::IsNearlyEqual(TopUpright, HitboxTop(*Player), 1.0));

	Player->GetRifle()->LeaveScope();
	Test.Run(0.3f);
	TestTrue(TEXT("And back down"), FMath::Abs(BelowEye() - Carried) < 1.0);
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

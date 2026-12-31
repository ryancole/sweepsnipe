// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/ViewArmComponent.h"
#include "Animation/AnimationAsset.h"
#include "Engine/SkeletalMesh.h"
#include "Player/ForeEndGrip.h"
#include "Player/LimbPose.h"

UViewArmComponent::UViewArmComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	SetOnlyOwnerSee(true);
	SetCastShadow(false);
	bReceivesDecals = false;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// The mesh's own bounds would be around the whole body.
	bUseAttachParentBound = true;
}

void UViewArmComponent::Setup(USkeletalMesh* InMesh, UAnimationAsset* Stance, FName InRifleHandBone, const FTransform& InRifleInHand)
{
	if (!InMesh || !Stance)
	{
		return;
	}
	RifleHandBone = InRifleHandBone;
	RifleInHand = InRifleInHand;

	bNoSkeletonUpdate = false;
	SetSkeletalMesh(InMesh);
	PlayAnimation(Stance, false);
	Stop();
	SetPosition(0.f, false);
	TickAnimation(0.f, false);
	RefreshPose();
	SetRelativeTransform(RifleInMesh.Inverse());
	bReady = true;
}

void UViewArmComponent::SetHands(const FHand& Left, const FHand& Right, const FVector& InElbowLag)
{
	const bool bWasAtRest = LeftHand.Weight <= 0.f && RightHand.Weight <= 0.f && ElbowLag.IsZero();
	const bool bAtRest = Left.Weight <= 0.f && Right.Weight <= 0.f && InElbowLag.IsZero();
	LeftHand = Left;
	RightHand = Right;
	ElbowLag = InElbowLag;
	if (bReady && !(bWasAtRest && bAtRest))
	{
		RefreshPose();
	}
}

void UViewArmComponent::SetForeEndGrip(bool bInForeEndGrip)
{
	const bool bChanged = bForeEndGrip != bInForeEndGrip;
	bForeEndGrip = bInForeEndGrip;
	if (bReady && bChanged)
	{
		RefreshPose();
	}
}

void UViewArmComponent::RefreshPose()
{
	// Between these calls the pose doesn't change, so the component needn't update it.
	bNoSkeletonUpdate = false;
	RefreshBoneTransforms();
	bNoSkeletonUpdate = true;
	MarkRenderDynamicDataDirty();
}

void UViewArmComponent::FinalizeBoneTransform()
{
	PoseArms(GetEditableComponentSpaceTransforms());
	Super::FinalizeBoneTransform();
}

void UViewArmComponent::PoseArms(TArray<FTransform>& Pose)
{
	const USkeletalMesh* Asset = GetSkeletalMeshAsset();
	if (!Asset || Pose.Num() != Asset->GetRefSkeleton().GetNum())
	{
		return;
	}
	const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
	const int32 RifleHand = Skeleton.FindBoneIndex(RifleHandBone);
	if (RifleHand == INDEX_NONE)
	{
		return;
	}
	RifleInMesh = RifleInHand * Pose[RifleHand];

	// How each joint moves everything that hangs from it.
	SweepSnipe::LimbPose::FMoves Moves;
	FVector Shoulders = FVector::ZeroVector;
	auto SwingArm = [&](bool bLeft, const FHand& Hold, const FVector& ForearmDirection, const FVector& UpperArmDirection)
	{
		const SweepSnipe::LimbPose::FLimb Arm = SweepSnipe::LimbPose::FLimb::Arm(Skeleton, bLeft);
		if (!Arm.IsValid())
		{
			return false;
		}
		const FTransform OldHand = Pose[Arm.End];
		const FVector OldElbow = Pose[Arm.Lower].GetLocation();
		const FVector OldShoulder = Pose[Arm.Upper].GetLocation();

		FTransform NewHand = bLeft && bForeEndGrip ? SweepSnipe::ForeEndGrip::Hand() * RifleInMesh : OldHand;
		FVector ToElbow = ForearmDirection.GetSafeNormal();
		if (Hold.Weight > 0.f)
		{
			const FTransform Held = Hold.Grip * RifleInMesh;
			NewHand.SetLocation(FMath::Lerp(NewHand.GetLocation(), Held.GetLocation(), Hold.Weight));
			NewHand.SetRotation(FQuat::Slerp(NewHand.GetRotation(), Held.GetRotation(), Hold.Weight));
			ToElbow = FMath::Lerp(ToElbow, Hold.ForearmDirection.GetSafeNormal(), Hold.Weight).GetSafeNormal();
		}
		// The forearm keeps its length, so an elbow that lags only swings about the wrist.
		ToElbow = (ToElbow * FVector::Dist(OldElbow, OldHand.GetLocation()) + ElbowLag).GetSafeNormal();
		ToElbow = RifleInMesh.TransformVectorNoScale(ToElbow);
		const FVector ToShoulder = RifleInMesh.TransformVectorNoScale(UpperArmDirection.GetSafeNormal());

		// From the hand up, the forearm swings around the wrist and the upper arm around the elbow, keeping their lengths.
		const FVector Wrist = NewHand.GetLocation();
		const FVector Elbow = Wrist + ToElbow * FVector::Dist(OldElbow, OldHand.GetLocation());
		const FVector Shoulder = Elbow + ToShoulder * FVector::Dist(OldShoulder, OldElbow);
		auto MoveTo = [](const FVector& From, const FVector& To, const FQuat& Turn) { return FTransform(Turn, To - Turn.RotateVector(From)); };
		Moves.Add(Arm.End, MoveTo(OldHand.GetLocation(), Wrist, NewHand.GetRotation() * OldHand.GetRotation().Inverse()));
		Moves.Add(Arm.Lower, MoveTo(OldElbow, Elbow, FQuat::FindBetweenVectors(OldElbow - OldHand.GetLocation(), ToElbow)));
		Moves.Add(Arm.Upper, MoveTo(OldShoulder, Shoulder, FQuat::FindBetweenVectors(OldShoulder - OldElbow, ToShoulder)));
		Shoulders += Shoulder * 0.5f;
		return true;
	};
	if (!SwingArm(true, LeftHand, LeftForearmDirection, LeftUpperArmDirection)
		|| !SwingArm(false, RightHand, RightForearmDirection, RightUpperArmDirection))
	{
		return;
	}

	// The rest of the body shrinks to a point between the shoulders, out of sight.
	const FTransform Collapsed(FQuat::Identity, Shoulders, FVector::ZeroVector);
	SweepSnipe::LimbPose::MoveBones(Skeleton, Pose, Moves, &Collapsed);
	const int32 Left = SweepSnipe::LimbPose::FLimb::Arm(Skeleton, true).End;
	if (bForeEndGrip)
	{
		SweepSnipe::ForeEndGrip::Wrap(Skeleton, Pose, Left, 1.f - LeftHand.Weight);
	}
	SweepSnipe::LimbPose::OpenFingers(Skeleton, Pose, Left, LeftHand.Open);
	SweepSnipe::LimbPose::OpenFingers(Skeleton, Pose, SweepSnipe::LimbPose::FLimb::Arm(Skeleton, false).End, RightHand.Open);
}

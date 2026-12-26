// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/BodyMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Player/ArmPose.h"
#include "TwoBoneIK.h"

void UBodyMeshComponent::SetRifle(UStaticMeshComponent* InRifle, FName InRifleHandBone)
{
	Rifle = InRifle;
	RifleHandBone = InRifleHandBone;
	RifleInHand = InRifle->GetRelativeTransform();
}

void UBodyMeshComponent::SetReload(const SweepSnipe::ReloadAnimation::FPose& InReload)
{
	Reload = InReload;
	bReloading = true;
}

void UBodyMeshComponent::ClearReload()
{
	if (bReloading)
	{
		bReloading = false;
		if (Rifle)
		{
			Rifle->SetRelativeTransform(RifleInHand);
		}
	}
}

void UBodyMeshComponent::FinalizeBoneTransform()
{
	if (bReloading)
	{
		PoseReload(GetEditableComponentSpaceTransforms());
	}
	Super::FinalizeBoneTransform();
}

void UBodyMeshComponent::PoseReload(TArray<FTransform>& Pose)
{
	using namespace SweepSnipe;
	const USkeletalMesh* Asset = GetSkeletalMeshAsset();
	if (!Asset || !Rifle || Pose.Num() != Asset->GetRefSkeleton().GetNum())
	{
		return;
	}
	const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
	const int32 RifleHand = Skeleton.FindBoneIndex(RifleHandBone);
	const ArmPose::FArmBones LeftArm(Skeleton, true);
	const ArmPose::FArmBones RightArm(Skeleton, false);
	if (RifleHand == INDEX_NONE || !LeftArm.IsValid() || !RightArm.IsValid())
	{
		return;
	}
	const FTransform OldRifle = RifleInHand * Pose[RifleHand];
	const FTransform NewRifle = FTransform(Reload.RifleTurn * RifleMovement, Reload.RifleOffset * RifleMovement) * OldRifle;

	ArmPose::FMoves Moves;
	auto Reach = [&](const ArmPose::FArmBones& Arm, const ReloadAnimation::FHand& Hold)
	{
		// The hand keeps its place on the rifle, or goes to what it holds.
		FTransform Hand = Pose[Arm.Hand].GetRelativeTransform(OldRifle);
		Hand.SetLocation(FMath::Lerp(Hand.GetLocation(), Hold.Grip.GetLocation(), Hold.Weight));
		Hand.SetRotation(FQuat::Slerp(Hand.GetRotation(), Hold.Grip.GetRotation(), Hold.Weight));
		Hand = Hand * NewRifle;

		FTransform UpperArm = Pose[Arm.UpperArm];
		FTransform Forearm = Pose[Arm.Forearm];
		FTransform End = Pose[Arm.Hand];
		AnimationCore::SolveTwoBoneIK(UpperArm, Forearm, End, /*JointTarget*/ Pose[Arm.Forearm].GetLocation(), Hand.GetLocation(), /*bAllowStretching*/ false, 1.0, 1.0);
		End.SetRotation(Hand.GetRotation());
		Moves.Add(Arm.UpperArm, Pose[Arm.UpperArm].Inverse() * UpperArm);
		Moves.Add(Arm.Forearm, Pose[Arm.Forearm].Inverse() * Forearm);
		Moves.Add(Arm.Hand, Pose[Arm.Hand].Inverse() * End);
	};
	Reach(LeftArm, Reload.LeftHand);
	Reach(RightArm, Reload.RightHand);
	ArmPose::MoveBones(Skeleton, Pose, Moves);

	// It hangs from the hand, which may have let go of it.
	Rifle->SetRelativeTransform(NewRifle.GetRelativeTransform(Pose[RifleHand]));
}

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/BodyMeshComponent.h"
#include "Animation/AnimationAsset.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Player/ArmPose.h"
#include "TwoBoneIK.h"

namespace
{
	FTransform Blend(const FTransform& From, const FTransform& To, float Weight)
	{
		FTransform Result;
		Result.Blend(From, To, Weight);
		return Result;
	}
}

void UBodyMeshComponent::SetRifle(UStaticMeshComponent* InRifle, FName InRifleHandBone, UAnimationAsset* InStance)
{
	Rifle = InRifle;
	RifleHandBone = InRifleHandBone;
	RifleInHand = InRifle->GetRelativeTransform();
	if (GetSkeletalMeshAsset() && InStance)
	{
		PlayAnimation(InStance, false);
		Stop();
		SetPosition(0.f, false);
		TickAnimation(0.f, false);
		RefreshBoneTransforms();
		Stance = GetComponentSpaceTransforms();
	}
}

void UBodyMeshComponent::SetReload(const SweepSnipe::ReloadAnimation::FPose& InReload)
{
	Reload = InReload;
	bReloading = true;
}

void UBodyMeshComponent::FinalizeBoneTransform()
{
	if (bReloading || HoldWeight > 0.f)
	{
		PoseRifle(GetEditableComponentSpaceTransforms());
	}
	else if (bRifleMoved)
	{
		Rifle->SetRelativeTransform(RifleInHand);
		bRifleMoved = false;
	}
	Super::FinalizeBoneTransform();
}

void UBodyMeshComponent::PoseRifle(TArray<FTransform>& Pose)
{
	using namespace SweepSnipe;
	const USkeletalMesh* Asset = GetSkeletalMeshAsset();
	if (!Asset || !Rifle || Pose.Num() != Asset->GetRefSkeleton().GetNum() || Stance.Num() != Pose.Num())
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

	// Held as in the stance, it points where the body faces, whichever way the shoulders lean, and moves with them.
	auto Shoulders = [&](const TArray<FTransform>& In) { return (In[LeftArm.UpperArm].GetLocation() + In[RightArm.UpperArm].GetLocation()) * 0.5f; };
	const FTransform OldRifle = RifleInHand * Pose[RifleHand];
	const FTransform StanceRifle = RifleInHand * Stance[RifleHand];
	FTransform Held = StanceRifle;
	Held.AddToTranslation(Shoulders(Pose) - Shoulders(Stance));
	FTransform NewRifle = Blend(OldRifle, Held, HoldWeight);
	if (bReloading)
	{
		NewRifle = FTransform(Reload.RifleTurn * RifleMovement, Reload.RifleOffset * RifleMovement) * NewRifle;
	}

	ArmPose::FMoves Moves;
	auto Reach = [&](const ArmPose::FArmBones& Arm, const ReloadAnimation::FHand& Hold)
	{
		// The hand keeps its place on the rifle, or goes to what it holds.
		FTransform Hand = Blend(Pose[Arm.Hand].GetRelativeTransform(OldRifle), Stance[Arm.Hand].GetRelativeTransform(StanceRifle), HoldWeight);
		if (bReloading)
		{
			Hand = Blend(Hand, Hold.Grip, Hold.Weight);
		}
		Hand = Hand * NewRifle;

		FTransform UpperArm = Pose[Arm.UpperArm];
		FTransform Forearm = Pose[Arm.Forearm];
		FTransform End = Pose[Arm.Hand];
		const FVector StanceElbow = UpperArm.GetLocation() + Stance[Arm.Forearm].GetLocation() - Stance[Arm.UpperArm].GetLocation();
		const FVector ElbowTarget = FMath::Lerp(Forearm.GetLocation(), StanceElbow, HoldWeight);
		AnimationCore::SolveTwoBoneIK(UpperArm, Forearm, End, ElbowTarget, Hand.GetLocation(), /*bAllowStretching*/ false, 1.0, 1.0);
		End.SetRotation(Hand.GetRotation());
		Moves.Add(Arm.UpperArm, Pose[Arm.UpperArm].Inverse() * UpperArm);
		Moves.Add(Arm.Forearm, Pose[Arm.Forearm].Inverse() * Forearm);
		Moves.Add(Arm.Hand, Pose[Arm.Hand].Inverse() * End);
	};
	Reach(LeftArm, Reload.LeftHand);
	Reach(RightArm, Reload.RightHand);
	ArmPose::MoveBones(Skeleton, Pose, Moves);

	if (HoldWeight > 0.f)
	{
		// Close the fingers as in the stance.
		TArray<int32, TInlineAllocator<128>> HandOf;
		HandOf.Init(INDEX_NONE, Pose.Num());
		for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
		{
			const int32 Parent = Skeleton.GetParentIndex(Bone);
			if (Bone == LeftArm.Hand || Bone == RightArm.Hand)
			{
				HandOf[Bone] = Bone;
			}
			else if (Parent != INDEX_NONE && HandOf[Parent] != INDEX_NONE)
			{
				const int32 Hand = HandOf[Bone] = HandOf[Parent];
				Pose[Bone] = Blend(Pose[Bone].GetRelativeTransform(Pose[Hand]), Stance[Bone].GetRelativeTransform(Stance[Hand]), HoldWeight) * Pose[Hand];
			}
		}
	}

	// It hangs from the hand, which may have let go of it.
	Rifle->SetRelativeTransform(NewRifle.GetRelativeTransform(Pose[RifleHand]));
	bRifleMoved = true;
}

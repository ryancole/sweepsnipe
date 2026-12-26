// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/ViewArmComponent.h"
#include "Animation/AnimationAsset.h"
#include "Engine/SkeletalMesh.h"

namespace
{
	const FName UpperArmBone(TEXT("upperarm_l"));
	const FName ForearmBone(TEXT("lowerarm_l"));
	const FName HandBone(TEXT("hand_l"));
}

UViewArmComponent::UViewArmComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	SetOnlyOwnerSee(true);
	SetCastShadow(false);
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
	RefreshBoneTransforms();
	SetRelativeTransform(RifleInMesh.Inverse());

	// The pose never changes again.
	bNoSkeletonUpdate = true;
	MarkRenderDynamicDataDirty();
}

void UViewArmComponent::FinalizeBoneTransform()
{
	PoseArm(GetEditableComponentSpaceTransforms());
	Super::FinalizeBoneTransform();
}

void UViewArmComponent::PoseArm(TArray<FTransform>& Pose)
{
	const USkeletalMesh* Asset = GetSkeletalMeshAsset();
	if (!Asset || Pose.Num() != Asset->GetRefSkeleton().GetNum())
	{
		return;
	}
	const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
	const int32 RifleHand = Skeleton.FindBoneIndex(RifleHandBone);
	const int32 UpperArm = Skeleton.FindBoneIndex(UpperArmBone);
	const int32 Forearm = Skeleton.FindBoneIndex(ForearmBone);
	const int32 Hand = Skeleton.FindBoneIndex(HandBone);
	if (RifleHand == INDEX_NONE || UpperArm == INDEX_NONE || Forearm == INDEX_NONE || Hand == INDEX_NONE)
	{
		return;
	}
	RifleInMesh = RifleInHand * Pose[RifleHand];

	// Swing the forearm around the wrist and the upper arm around the elbow, keeping their lengths.
	const FVector OldShoulder = Pose[UpperArm].GetLocation();
	const FVector OldElbow = Pose[Forearm].GetLocation();
	const FVector Wrist = Pose[Hand].GetLocation();
	const FVector ToElbow = RifleInMesh.TransformVectorNoScale(ForearmDirection.GetSafeNormal());
	const FVector ToShoulder = RifleInMesh.TransformVectorNoScale(UpperArmDirection.GetSafeNormal());
	const FVector Elbow = Wrist + ToElbow * FVector::Dist(OldElbow, Wrist);
	const FVector Shoulder = Elbow + ToShoulder * FVector::Dist(OldShoulder, OldElbow);
	const FQuat ForearmTurn = FQuat::FindBetweenVectors(OldElbow - Wrist, ToElbow);
	const FQuat UpperArmTurn = FQuat::FindBetweenVectors(OldShoulder - OldElbow, ToShoulder);

	// Each bone moves with the nearest of the three joints above it; parents come before their children.
	TArray<int32> Joint;
	Joint.Init(INDEX_NONE, Pose.Num());
	for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
	{
		const int32 Parent = Skeleton.GetParentIndex(Bone);
		const bool bJoint = Bone == UpperArm || Bone == Forearm || Bone == Hand;
		Joint[Bone] = bJoint ? Bone : (Parent != INDEX_NONE ? Joint[Parent] : INDEX_NONE);

		FTransform& Transform = Pose[Bone];
		if (Joint[Bone] == UpperArm)
		{
			Transform.SetLocation(Elbow + UpperArmTurn.RotateVector(Transform.GetLocation() - OldElbow));
			Transform.SetRotation(UpperArmTurn * Transform.GetRotation());
		}
		else if (Joint[Bone] == Forearm)
		{
			Transform.SetLocation(Wrist + ForearmTurn.RotateVector(Transform.GetLocation() - Wrist));
			Transform.SetRotation(ForearmTurn * Transform.GetRotation());
		}
		else if (Joint[Bone] == INDEX_NONE)
		{
			// The rest of the body shrinks to a point in the shoulder, out of sight.
			Transform = FTransform(FQuat::Identity, Shoulder, FVector::ZeroVector);
		}
	}
}

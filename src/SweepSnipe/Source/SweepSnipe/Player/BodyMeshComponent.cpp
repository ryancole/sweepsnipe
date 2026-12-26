// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/BodyMeshComponent.h"
#include "Animation/AnimationAsset.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Player/LimbPose.h"
#include "Settings/SweepSnipeSettings.h"

namespace
{
	/** Knees that must bend further bend this way (cm, mesh space: +Y is forward). */
	constexpr float KneeForward = 20.f;

	/** The top of the head as shots hit it, in the pose's space; it fits the helmet. */
	float HeadTop(const FReferenceSkeleton& Skeleton, const TArray<FTransform>& Pose)
	{
		float Top = 0.f;
		for (const FDamageSectionDef& Section : USweepSnipeSettings::Get().DamageSections)
		{
			const int32 BoneA = Section.Type == EDamageSection::Head ? Skeleton.FindBoneIndex(Section.BoneA) : INDEX_NONE;
			if (BoneA != INDEX_NONE)
			{
				const int32 OwnBoneB = Section.BoneB.IsNone() ? INDEX_NONE : Skeleton.FindBoneIndex(Section.BoneB);
				const FTransform& B = Pose[OwnBoneB != INDEX_NONE ? OwnBoneB : BoneA];
				Top = FMath::Max(Top, float(FMath::Max(Pose[BoneA].TransformPosition(Section.OffsetA).Z, B.TransformPosition(Section.OffsetB).Z)) + Section.Radius);
			}
		}
		return Top;
	}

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
	Lower(GetEditableComponentSpaceTransforms());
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

void UBodyMeshComponent::Lower(TArray<FTransform>& Pose)
{
	using namespace SweepSnipe;
	const USkeletalMesh* Asset = GetSkeletalMeshAsset();
	if (!Asset || Pose.Num() != Asset->GetRefSkeleton().GetNum())
	{
		return;
	}
	const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
	const int32 Pelvis = Skeleton.FindBoneIndex(TEXT("pelvis"));
	const LimbPose::FLimb Legs[] = { LimbPose::FLimb::Leg(Skeleton, true), LimbPose::FLimb::Leg(Skeleton, false) };
	if (Pelvis == INDEX_NONE || !Legs[0].IsValid() || !Legs[1].IsValid())
	{
		return;
	}
	if (!Leader)
	{
		LoweredBy = MaxHeight > 0.f ? FMath::Max(HeadTop(Skeleton, Pose) - MaxHeight, 0.f) : 0.f;
	}
	const float Drop = Leader ? Leader->LoweredBy : LoweredBy;
	if (Drop <= 0.f)
	{
		return;
	}

	// The hips sink and the knees bend; the feet stay where the animation puts them.
	const FVector Down(0.f, 0.f, -Drop);
	LimbPose::FMoves Moves;
	Moves.Add(Pelvis, FTransform(Down));
	for (const LimbPose::FLimb& Leg : Legs)
	{
		LimbPose::Reach(Pose, Leg, Pose[Leg.Upper].GetLocation() + Down, Pose[Leg.Lower].GetLocation() + FVector(0.f, KneeForward, 0.f), Pose[Leg.End], Moves);
	}
	LimbPose::MoveBones(Skeleton, Pose, Moves);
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
	const LimbPose::FLimb LeftArm = LimbPose::FLimb::Arm(Skeleton, true);
	const LimbPose::FLimb RightArm = LimbPose::FLimb::Arm(Skeleton, false);
	if (RifleHand == INDEX_NONE || !LeftArm.IsValid() || !RightArm.IsValid())
	{
		return;
	}

	// Held as in the stance, it points where the body faces, whichever way the shoulders lean, and moves with them.
	auto Shoulders = [&](const TArray<FTransform>& In) { return (In[LeftArm.Upper].GetLocation() + In[RightArm.Upper].GetLocation()) * 0.5f; };
	const FTransform OldRifle = RifleInHand * Pose[RifleHand];
	const FTransform StanceRifle = RifleInHand * Stance[RifleHand];
	FTransform StanceHeld = StanceRifle;
	StanceHeld.AddToTranslation(Shoulders(Pose) - Shoulders(Stance));
	FTransform NewRifle = Blend(OldRifle, StanceHeld, HoldWeight);
	if (bReloading)
	{
		NewRifle = FTransform(Reload.RifleTurn * RifleMovement, Reload.RifleOffset * RifleMovement) * NewRifle;
	}

	LimbPose::FMoves Moves;
	auto Hold = [&](const LimbPose::FLimb& Arm, const ReloadAnimation::FHand& Held)
	{
		// The hand keeps its place on the rifle, or goes to what it holds.
		FTransform Hand = Blend(Pose[Arm.End].GetRelativeTransform(OldRifle), Stance[Arm.End].GetRelativeTransform(StanceRifle), HoldWeight);
		if (bReloading)
		{
			Hand = Blend(Hand, Held.Grip, Held.Weight);
		}
		Hand = Hand * NewRifle;

		const FVector Shoulder = Pose[Arm.Upper].GetLocation();
		const FVector StanceElbow = Shoulder + Stance[Arm.Lower].GetLocation() - Stance[Arm.Upper].GetLocation();
		LimbPose::Reach(Pose, Arm, Shoulder, FMath::Lerp(Pose[Arm.Lower].GetLocation(), StanceElbow, HoldWeight), Hand, Moves);
	};
	Hold(LeftArm, Reload.LeftHand);
	Hold(RightArm, Reload.RightHand);
	LimbPose::MoveBones(Skeleton, Pose, Moves);

	if (HoldWeight > 0.f)
	{
		// Close the fingers as in the stance.
		TArray<int32, TInlineAllocator<128>> HandOf;
		HandOf.Init(INDEX_NONE, Pose.Num());
		for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
		{
			const int32 Parent = Skeleton.GetParentIndex(Bone);
			if (Bone == LeftArm.End || Bone == RightArm.End)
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

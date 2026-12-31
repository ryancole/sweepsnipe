// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/LimbPose.h"
#include "ReferenceSkeleton.h"
#include "TwoBoneIK.h"

namespace SweepSnipe::LimbPose
{
	FLimb FLimb::Arm(const FReferenceSkeleton& Skeleton, bool bLeft)
	{
		return { Skeleton.FindBoneIndex(bLeft ? TEXT("upperarm_l") : TEXT("upperarm_r")), Skeleton.FindBoneIndex(bLeft ? TEXT("lowerarm_l") : TEXT("lowerarm_r")),
			Skeleton.FindBoneIndex(bLeft ? TEXT("hand_l") : TEXT("hand_r")) };
	}

	FLimb FLimb::Leg(const FReferenceSkeleton& Skeleton, bool bLeft)
	{
		return { Skeleton.FindBoneIndex(bLeft ? TEXT("thigh_l") : TEXT("thigh_r")), Skeleton.FindBoneIndex(bLeft ? TEXT("calf_l") : TEXT("calf_r")),
			Skeleton.FindBoneIndex(bLeft ? TEXT("foot_l") : TEXT("foot_r")) };
	}

	void Reach(const TArray<FTransform>& Pose, const FLimb& Limb, const FVector& Root, const FVector& JointTarget, const FTransform& Target, FMoves& OutMoves)
	{
		const FVector Shift = Root - Pose[Limb.Upper].GetLocation();
		FTransform Upper = Pose[Limb.Upper];
		FTransform Lower = Pose[Limb.Lower];
		FTransform End = Pose[Limb.End];
		for (FTransform* Bone : { &Upper, &Lower, &End })
		{
			Bone->AddToTranslation(Shift);
		}
		AnimationCore::SolveTwoBoneIK(Upper, Lower, End, JointTarget, Target.GetLocation(), /*bAllowStretching*/ false, 1.0, 1.0);
		End.SetRotation(Target.GetRotation());
		OutMoves.Add(Limb.Upper, Pose[Limb.Upper].Inverse() * Upper);
		OutMoves.Add(Limb.Lower, Pose[Limb.Lower].Inverse() * Lower);
		OutMoves.Add(Limb.End, Pose[Limb.End].Inverse() * End);
	}

	void MoveBones(const FReferenceSkeleton& Skeleton, TArray<FTransform>& Pose, const FMoves& Moves, const FTransform* Rest)
	{
		// The nearest moved bone at or above each one; parents come before their children.
		TArray<int32, TInlineAllocator<128>> Mover;
		Mover.Init(INDEX_NONE, Pose.Num());
		for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
		{
			const int32 Parent = Skeleton.GetParentIndex(Bone);
			Mover[Bone] = Moves.Contains(Bone) ? Bone : (Parent != INDEX_NONE ? Mover[Parent] : INDEX_NONE);
			if (Mover[Bone] != INDEX_NONE)
			{
				Pose[Bone] = Pose[Bone] * Moves[Mover[Bone]];
			}
			else if (Rest)
			{
				Pose[Bone] = *Rest;
			}
		}
	}

	void TurnFingers(const FReferenceSkeleton& Skeleton, TArray<FTransform>& Pose, int32 Hand, float Weight, TFunctionRef<FQuat(int32 Bone)> Target)
	{
		if (Weight <= 0.f)
		{
			return;
		}
		// The hand's bones as they were, since each is relative to a parent that has already changed.
		TMap<int32, FTransform, TInlineSetAllocator<32>> Before;
		Before.Add(Hand, Pose[Hand]);
		for (int32 Bone = Hand + 1; Bone < Pose.Num(); ++Bone)
		{
			const int32 Parent = Skeleton.GetParentIndex(Bone);
			const FTransform* ParentBefore = Before.Find(Parent);
			if (!ParentBefore)
			{
				continue;
			}
			FTransform Local = Pose[Bone].GetRelativeTransform(*ParentBefore);
			Local.SetRotation(FQuat::Slerp(Local.GetRotation(), Target(Bone), Weight));
			Before.Add(Bone, Pose[Bone]);
			Pose[Bone] = Local * Pose[Parent];
		}
	}

	void OpenFingers(const FReferenceSkeleton& Skeleton, TArray<FTransform>& Pose, int32 Hand, float Open)
	{
		TurnFingers(Skeleton, Pose, Hand, Open, [&Skeleton](int32 Bone) { return Skeleton.GetRefBonePose()[Bone].GetRotation(); });
	}

	void TwistTorso(const FReferenceSkeleton& Skeleton, TArray<FTransform>& Pose, float Degrees)
	{
		const int32 Waist = Skeleton.FindBoneIndex(TEXT("spine_02"));
		const int32 Chest = Skeleton.FindBoneIndex(TEXT("spine_04"));
		const int32 Neck = Skeleton.FindBoneIndex(TEXT("neck_01"));
		if (Degrees == 0.f || Waist == INDEX_NONE || Chest == INDEX_NONE || Neck == INDEX_NONE)
		{
			return;
		}
		// About the line from the waist to the neck, however far the body leans, so the head stays where it is.
		const FVector Base = Pose[Waist].GetLocation();
		const FVector Axis = (Pose[Neck].GetLocation() - Base).GetSafeNormal();
		auto Turn = [&](float Angle)
		{
			const FQuat Rotation(Axis, FMath::DegreesToRadians(Angle));
			return FTransform(Rotation, Base - Rotation.RotateVector(Base));
		};
		FMoves Moves;
		Moves.Add(Waist, Turn(Degrees * 0.5f));
		Moves.Add(Chest, Turn(Degrees));
		Moves.Add(Neck, FTransform::Identity);
		MoveBones(Skeleton, Pose, Moves);
	}
}

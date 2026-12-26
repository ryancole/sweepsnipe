// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/ArmPose.h"
#include "ReferenceSkeleton.h"

namespace SweepSnipe::ArmPose
{
	FArmBones::FArmBones(const FReferenceSkeleton& Skeleton, bool bLeft)
		: UpperArm(Skeleton.FindBoneIndex(bLeft ? TEXT("upperarm_l") : TEXT("upperarm_r")))
		, Forearm(Skeleton.FindBoneIndex(bLeft ? TEXT("lowerarm_l") : TEXT("lowerarm_r")))
		, Hand(Skeleton.FindBoneIndex(bLeft ? TEXT("hand_l") : TEXT("hand_r")))
	{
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
}

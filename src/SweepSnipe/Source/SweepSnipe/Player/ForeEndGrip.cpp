// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/ForeEndGrip.h"
#include "Algo/Find.h"
#include "Player/AnimationKeys.h"
#include "Player/LimbPose.h"
#include "ReferenceSkeleton.h"

namespace SweepSnipe::ForeEndGrip
{
	namespace
	{
		/** A joint's turn from the reference pose, where the hand is open (degrees). */
		struct FJoint
		{
			const TCHAR* Bone;
			/** Toward the palm. */
			float Curl;
			/** Sideways, across the palm. */
			float Spread = 0.f;
			float Twist = 0.f;
		};

		const FJoint Joints[] = {
			{ TEXT("thumb_01_l"), -10.f, 24.f, -50.f },
			{ TEXT("thumb_02_l"), -12.f },
			{ TEXT("thumb_03_l"), 26.f },
			{ TEXT("index_01_l"), 0.f, -8.f },
			{ TEXT("index_02_l"), 0.f },
			{ TEXT("index_03_l"), 32.f },
			{ TEXT("middle_01_l"), 7.f },
			{ TEXT("middle_02_l"), 24.f },
			{ TEXT("middle_03_l"), 0.f },
			{ TEXT("ring_01_l"), 23.f, 3.f },
			{ TEXT("ring_02_l"), 18.f },
			{ TEXT("ring_03_l"), 0.f },
			{ TEXT("pinky_01_l"), 25.f, 6.f },
			{ TEXT("pinky_02_l"), 18.f },
			{ TEXT("pinky_03_l"), 0.f },
		};
	}

	const FTransform& Hand()
	{
		static const FTransform Result = AnimationKeys::HandAround(FVector(35.5f, -6.f, -2.4f), FVector(0.62f, 0.76f, 0.15f), FVector(0.05f, 0.f, 1.f), 0.f, 0.f, true);
		return Result;
	}

	void Wrap(const FReferenceSkeleton& Skeleton, TArray<FTransform>& Pose, int32 Hand, float Weight)
	{
		LimbPose::TurnFingers(Skeleton, Pose, Hand, Weight, [&Skeleton](int32 Bone)
		{
			const FQuat Open = Skeleton.GetRefBonePose()[Bone].GetRotation();
			const FName Name = Skeleton.GetBoneName(Bone);
			const FJoint* Joint = Algo::FindByPredicate(Joints, [Name](const FJoint& Each) { return Name == Each.Bone; });
			if (!Joint)
			{
				return Open;
			}
			// About the bone's own axes: a finger bends about its Z.
			return Open * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Joint->Twist)) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Joint->Spread))
				* FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(-Joint->Curl));
		});
	}
}

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FReferenceSkeleton;

/** Moving a mannequin's arms in component space, after its animation. */
namespace SweepSnipe::ArmPose
{
	struct FArmBones
	{
		int32 UpperArm = INDEX_NONE;
		int32 Forearm = INDEX_NONE;
		int32 Hand = INDEX_NONE;

		FArmBones(const FReferenceSkeleton& Skeleton, bool bLeft);
		bool IsValid() const { return UpperArm != INDEX_NONE && Forearm != INDEX_NONE && Hand != INDEX_NONE; }
	};

	/** Component-space moves by bone. */
	using FMoves = TMap<int32, FTransform, TInlineSetAllocator<8>>;

	/**
	 * Moves each bone in Moves and everything hanging from it, up to the next bone in Moves. The bones above them all stay
	 * put or, with Rest, all go there.
	 */
	void MoveBones(const FReferenceSkeleton& Skeleton, TArray<FTransform>& Pose, const FMoves& Moves, const FTransform* Rest = nullptr);
}

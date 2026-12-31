// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FReferenceSkeleton;

/** Moving a mannequin's arms and legs in component space, after its animation. */
namespace SweepSnipe::LimbPose
{
	/** An arm (upper arm, forearm, hand) or a leg (thigh, calf, foot). */
	struct FLimb
	{
		int32 Upper = INDEX_NONE;
		int32 Lower = INDEX_NONE;
		int32 End = INDEX_NONE;

		static FLimb Arm(const FReferenceSkeleton& Skeleton, bool bLeft);
		static FLimb Leg(const FReferenceSkeleton& Skeleton, bool bLeft);
		bool IsValid() const { return Upper != INDEX_NONE && Lower != INDEX_NONE && End != INDEX_NONE; }
	};

	/** Component-space moves by bone. */
	using FMoves = TMap<int32, FTransform, TInlineSetAllocator<8>>;

	/** Bends a limb hanging from Root so its end gets to Target, or as near as it reaches, with the joint toward JointTarget. */
	void Reach(const TArray<FTransform>& Pose, const FLimb& Limb, const FVector& Root, const FVector& JointTarget, const FTransform& Target, FMoves& OutMoves);

	/**
	 * Moves each bone in Moves and everything hanging from it, up to the next bone in Moves. The bones above them all stay
	 * put or, with Rest, all go there.
	 */
	void MoveBones(const FReferenceSkeleton& Skeleton, TArray<FTransform>& Pose, const FMoves& Moves, const FTransform* Rest = nullptr);

	/** Turns a hand's finger bones, relative to their parents, toward what Target says for each: all the way at a Weight of 1. */
	void TurnFingers(const FReferenceSkeleton& Skeleton, TArray<FTransform>& Pose, int32 Hand, float Weight, TFunctionRef<FQuat(int32 Bone)> Target);

	/** Straightens a hand's fingers toward the reference pose, where they're open (0..1). */
	void OpenFingers(const FReferenceSkeleton& Skeleton, TArray<FTransform>& Pose, int32 Hand, float Open);

	/** Turns the chest about the line of the spine, spread along it; the neck and head stay put. Positive brings the left shoulder forward. */
	void TwistTorso(const FReferenceSkeleton& Skeleton, TArray<FTransform>& Pose, float Degrees);
}

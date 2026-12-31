// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FReferenceSkeleton;

/**
 * The left hand's hold on the rifle's handguard: the palm under it, the thumb along its left side and the fingers up its
 * right. The stance animation's hand was made for another gun and only touches this one with the fingertips. Fitted to the
 * handguard in scripts/blender/create_rifle.py; change both together.
 */
namespace SweepSnipe::ForeEndGrip
{
	/** Where the hand bone is on the rifle (cm: X toward the muzzle, Y right, Z up, origin at the grip). */
	SWEEPSNIPE_API const FTransform& Hand();

	/** Wraps the left hand's fingers around the handguard; at less than 1, only part of the way from how they are. Hand is the hand bone's index. */
	void Wrap(const FReferenceSkeleton& Skeleton, TArray<FTransform>& Pose, int32 Hand, float Weight);
}

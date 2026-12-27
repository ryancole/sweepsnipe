// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Player/ReloadAnimation.h"

/**
 * The rocket launcher's movements, keyframed in code like the rifle's (see ReloadAnimation.h) and in the same terms: the
 * pair of tubes stands in for the magazine, and there's no bolt. In the launcher's space: cm, X toward the muzzle, Y right,
 * Z up, origin at the grip.
 */
namespace SweepSnipe::LauncherAnimation
{
	/** On the axis the pair of tubes turns about, which runs along X: where scripts/blender/create_launcher.py has it. */
	const FVector TubesAxis(0.f, 0.f, 17.5f);

	/** The length the reload's keys are timed for. Play passes a fraction, so another reload time stretches them. */
	constexpr float KeyedReloadSeconds = 3.5f;

	/** The breech is tipped open, the spent pair slides out of the front, a fresh one goes in, and it's settled again. */
	SWEEPSNIPE_API ReloadAnimation::FPose EvaluateReload(float Fraction);

	/** The kick of a shot, then the tubes turning half way round to bring up the other one. */
	constexpr float ShotSeconds = 0.7f;
	SWEEPSNIPE_API ReloadAnimation::FPose EvaluateShot(float Seconds);

	/** One gun going down out of view and another coming up, for a fraction (0..1) of a change of weapons. Both ends are at rest. */
	struct FSwitchPose
	{
		FVector Offset = FVector::ZeroVector;
		FRotator Turn = FRotator::ZeroRotator;
	};
	SWEEPSNIPE_API FSwitchPose EvaluateSwitch(float Fraction);
}

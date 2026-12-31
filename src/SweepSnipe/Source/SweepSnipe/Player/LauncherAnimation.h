// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Player/ReloadAnimation.h"

/**
 * The rocket launcher's movements, keyframed in code like the rifle's (see ReloadAnimation.h) and in the same terms. In the
 * launcher's space: cm, X toward the muzzle, Y right, Z up, origin at the grip.
 *
 * It holds two rockets: one in the breech and one on the tray above it. To feed, the breech's sleeve turns until its slot
 * faces up, the tray tips its rocket through it, and both go back. That's how the second rocket follows a shot, and how a
 * reload fills the breech: the hand only ever puts rockets on the tray.
 */
namespace SweepSnipe::LauncherAnimation
{
	// ---- The launcher's own shape (scripts/blender/create_launcher.py) ----

	/** On the axis the sleeve turns about, which runs along X and is the tube's. */
	const FVector BreechAxis(0.f, 0.f, 14.5f);

	/** On the tray's hinge, which runs along X too. */
	const FVector TrayHinge(0.f, 12.f, 20.95f);

	/** The middle of a rocket on the tray. */
	const FVector RocketOnTray(0.f, 0.f, 27.4f);

	/** Radians, from Y toward Z: how far the sleeve turns to open, and the tray to put its rocket in the breech. */
	constexpr float SleeveOpen = 2.2689f;
	constexpr float TrayTip = 0.9863f;

	struct FPose
	{
		/** Where the launcher and the hands are. Its Bolt and Magazine aren't used. */
		ReloadAnimation::FPose Held;

		/** On the body others see, where the launcher goes besides: its head is where the hand would pass. Along the aim, X forward, Y right, Z up. */
		FVector BodyOffset = FVector::ZeroVector;

		/** The moving pieces, relative to where they rest. Both rockets are the same mesh, which rests on the tray. */
		FTransform Sleeve = FTransform::Identity;
		FTransform Tray = FTransform::Identity;
		FTransform BreechRocket = FTransform::Identity;
		FTransform TrayRocket = FTransform::Identity;

		/** Whether they're there. */
		bool bBreechRocket = false;
		bool bTrayRocket = false;
	};

	/** At rest with this many rockets in it (0 to 2): the first is in the breech. */
	SWEEPSNIPE_API FPose EvaluateRest(int32 Loaded);

	/** The length the reload's keys are timed for. Play passes a fraction, so another reload time stretches them. */
	constexpr float KeyedReloadSeconds = 3.5f;

	/** The left hand brings up rockets one at a time and pushes them onto the tray, until there are To in place of From. */
	SWEEPSNIPE_API FPose EvaluateReload(float Fraction, int32 From, int32 To);

	/** The kick of a shot, then the next rocket feeding, if one is Left. */
	constexpr float ShotSeconds = 0.7f;
	SWEEPSNIPE_API FPose EvaluateShot(float Seconds, int32 Left);

	/** What makes a sound as it moves. */
	enum class ECue : uint8
	{
		/** A rocket snaps onto the tray. */
		Load,
		/** The sleeve starts to open for the tray. */
		Feed,
	};

	struct FCue
	{
		ECue Cue;
		/** A fraction of the reload, or seconds after the shot. */
		float Time;
	};
	SWEEPSNIPE_API TArray<FCue, TInlineAllocator<3>> GetReloadCues(int32 From, int32 To);
	SWEEPSNIPE_API TArray<FCue, TInlineAllocator<3>> GetShotCues(int32 Left);

	/** One gun going down out of view and another coming up, for a fraction (0..1) of a change of weapons. Both ends are at rest. */
	struct FSwitchPose
	{
		FVector Offset = FVector::ZeroVector;
		FRotator Turn = FRotator::ZeroRotator;
	};
	SWEEPSNIPE_API FSwitchPose EvaluateSwitch(float Fraction);
}

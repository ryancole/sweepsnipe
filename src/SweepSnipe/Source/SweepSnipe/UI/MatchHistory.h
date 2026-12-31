// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FPastMatch;
struct FSavedClip;

/** What the rows of the main menu's Past matches and Clips pages say. */
namespace SweepSnipe::MatchHistory
{
	/** Such as "Won 5 \u2013 3 against Ann", or with teammates "Won 20 \u2013 13, 4 against 3". */
	SWEEPSNIPE_API FText Title(const FPastMatch& Match);
	/** Such as "Drydock, 2 hours ago, rating +20". */
	SWEEPSNIPE_API FText Detail(const FPastMatch& Match, const FDateTime& UtcNow);
	/** Such as "Watch", or empty if it has no replay. */
	SWEEPSNIPE_API FText Replay(int32 ReplayVersion);
	/** Why its replay can't be watched. Empty if it can. */
	SWEEPSNIPE_API FText WhyNot(int32 ReplayVersion);

	/** Such as "No scope, Drydock". */
	SWEEPSNIPE_API FText Title(const FSavedClip& Clip);
	/** Such as "8 s, saved 2 hours ago". */
	SWEEPSNIPE_API FText Detail(const FSavedClip& Clip, const FDateTime& UtcNow);
}

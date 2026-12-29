// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FPastMatch;

/** What the rows of the main menu's Past matches page say. */
namespace SweepSnipe::MatchHistory
{
	/** Such as "Won 5 \u2013 3 against Ann". */
	SWEEPSNIPE_API FText Title(const FPastMatch& Match);
	/** Such as "Drydock, 2 hours ago, rating +20". */
	SWEEPSNIPE_API FText Detail(const FPastMatch& Match, const FDateTime& UtcNow);
	/** Such as "Watch", or empty if it has no replay. */
	SWEEPSNIPE_API FText Replay(const FPastMatch& Match);
	/** Why its replay can't be watched. Empty if it can. */
	SWEEPSNIPE_API FText WhyNot(const FPastMatch& Match);
}

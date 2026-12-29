// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class SWidget;
struct FLeaderboard;

/** The leaderboard as the main menu shows it: the player's own place, then the best players. */
namespace SweepSnipe::LeaderboardTable
{
	/** "#14 of 230", or that they have no place yet. */
	SWEEPSNIPE_API FText OwnPlace(const FLeaderboard& Leaderboard);

	TSharedRef<SWidget> Make(const FLeaderboard& Leaderboard);
}

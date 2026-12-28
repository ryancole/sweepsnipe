// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class SWidget;
struct FPlayerStats;

/** A player's stats as the main menu shows them, a line for each. */
namespace SweepSnipe::StatsTable
{
	struct FLine
	{
		FText Label;
		FText Value;
	};

	/** Rates that can't be worked out yet are a dash. */
	SWEEPSNIPE_API TArray<FLine> Overall(const FPlayerStats& Stats);
	SWEEPSNIPE_API TArray<FLine> KillsByWeapon(const FPlayerStats& Stats);

	/** What it takes to get to the next rank. Empty at the top. */
	SWEEPSNIPE_API FText NextRank(int64 Rating);

	/** With the player's rank above it. */
	TSharedRef<SWidget> Make(const FPlayerStats& Stats);
}

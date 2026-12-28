// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/PlayerRank.h"

#define LOCTEXT_NAMESPACE "SweepSnipeRank"

TConstArrayView<FPlayerRank> FPlayerRank::GetAll()
{
	// Everyone starts at 1200. The names of the icons are those of their files in Content/SweepSnipe/UI.
	static const FPlayerRank Ranks[] = {
		{ LOCTEXT("Stray", "Stray"), 0, "Rank1Stray" },
		{ LOCTEXT("Graze", "Graze"), 1000, "Rank2Graze" },
		{ LOCTEXT("Hit", "Hit"), 1150, "Rank3Hit" },
		{ LOCTEXT("Bullseye", "Bullseye"), 1300, "Rank4Bullseye" },
		{ LOCTEXT("Headshot", "Headshot"), 1450, "Rank5Headshot" },
		{ LOCTEXT("Sweep", "Sweep"), 1600, "Rank6Sweep" },
		{ LOCTEXT("CleanSweep", "Clean Sweep"), 1800, "Rank7CleanSweep" },
	};
	return Ranks;
}

const FPlayerRank& FPlayerRank::Of(int64 Rating)
{
	const TConstArrayView<FPlayerRank> Ranks = GetAll();
	int32 Index = Ranks.Num() - 1;
	while (Index > 0 && Rating < Ranks[Index].From)
	{
		--Index;
	}
	return Ranks[Index];
}

const FPlayerRank* FPlayerRank::GetNext() const
{
	return GetAll().FindByPredicate([this](const FPlayerRank& Other) { return Other.From > From; });
}

#undef LOCTEXT_NAMESPACE

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** The bracket a player's rating is in, from Recruit to 5 Star General. Only a way of showing the rating: the match service knows nothing of it. */
struct SWEEPSNIPE_API FPlayerRank
{
	/** "Sergeant, grade 2". No grade for the first, nor for a fourth, which has a name of its own. */
	FText Name;
	/** The lowest rating in it. The first takes everything below the second. */
	int64 From = 0;
	/** Its icon's, for HudStyle::Brush. */
	FName Icon;

	/** From lowest to highest. */
	static TConstArrayView<FPlayerRank> GetAll();
	static const FPlayerRank& Of(int64 Rating);
	/** The one above it, or null at the top. */
	const FPlayerRank* GetNext() const;

	/** "+20" or "-20". Empty for 0. */
	static FText ChangeText(int32 Change);
};

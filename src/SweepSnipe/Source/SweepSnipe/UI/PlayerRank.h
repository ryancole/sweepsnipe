// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** The bracket a player's rating is in, from a stray shot to a clean sweep. Only a way of showing the rating: the match service knows nothing of it. */
struct SWEEPSNIPE_API FPlayerRank
{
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
};

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

struct FPlayerRank;

/** What SRatingChange shows at one moment: the rating counts from the old one to the new, and the rank goes with it. Plain logic, so it can be unit tested. */
struct SWEEPSNIPE_API FRatingChangeMoment
{
	/** When the count starts, once the old rank has been there long enough to see, and how long it takes. */
	static constexpr float CountFrom = 0.9f;
	static constexpr float CountSeconds = 1.5f;

	int64 Rating = 0;
	const FPlayerRank* Rank = nullptr;
	/** How far the rating is from the rank's lowest to the next one's, from 0 to 1. */
	float Progress = 0.f;
	/** The rank it took the place of, and how many seconds ago. Null until the count reaches another. */
	const FPlayerRank* OldRank = nullptr;
	float RankAge = 0.f;

	/** @param NewRating After the change. @param Time Seconds since the animation began. */
	static FRatingChangeMoment At(int64 NewRating, int32 Change, float Time);
};

/**
 * What a match did to the player's rating, for the lobby: their rank's icon over a bar that fills or empties as the rating
 * counts to the new one. A promotion stamps the new icon onto the old; in a demotion the old one drops off. It starts by
 * itself when there's a change, stays once it's done, and takes no room while there's none.
 */
class SRatingChange : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SRatingChange) {}
		/** After the change. */
		SLATE_ATTRIBUTE(int32, Rating)
		/** 0 for none. */
		SLATE_ATTRIBUTE(int32, Change)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** The rating as far as it has counted, or not set without a change. */
	TOptional<int64> GetShownRating() const;
	/** The rating has yet to reach the new one. */
	bool IsCounting() const;

	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	/** Seconds since the change came. Whoever asks first starts it. */
	float GetTime() const;

	TAttribute<int32> Rating;
	TAttribute<int32> Change;
	/** The change being shown, and since when. */
	mutable FIntPoint Shown = FIntPoint::ZeroValue;
	mutable double StartTime = 0.0;
};

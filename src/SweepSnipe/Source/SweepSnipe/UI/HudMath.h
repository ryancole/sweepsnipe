// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** The HUD's rules as plain functions, no engine objects, so they can be unit tested. */
namespace SweepSnipe
{
	/**
	 * Where a target shows on the motion tracker: +X right, +Y down, 1 at the rim, with the viewer's facing up. Height is
	 * ignored. Returns false beyond Range.
	 */
	SWEEPSNIPE_API bool FindTrackerPosition(const FVector& Viewer, float ViewYawDegrees, const FVector& Target, float Range, FVector2f& OutPosition);

	/** One decimal, such as 8.7 or -4.7, and never -0.0. */
	SWEEPSNIPE_API FString FormatKda(float Kda);

	/** Whole minutes and seconds, such as 8:10. */
	SWEEPSNIPE_API FString FormatClock(float Seconds);

	/** The scope's range readout in whole metres, such as 128m, or dashes when nothing is in range (a negative distance). */
	SWEEPSNIPE_API FString FormatDistance(float DistanceCm);

	/** The scope's elevation readout: degrees above or below level, always signed, such as +3.2. Takes any winding. */
	SWEEPSNIPE_API FString FormatElevation(float PitchDegrees);

	/** Radius on screen (pixels from the middle) of a cone SpreadDegrees off the aim, for a view this wide. */
	SWEEPSNIPE_API float SpreadRadius(float SpreadDegrees, float HorizontalFovDegrees, float ScreenWidth);

	/** One player on the score screen. */
	struct FScoreLine
	{
		FString Name;
		int32 Kills = 0;
		int32 Deaths = 0;
		int32 Assists = 0;
		bool bMine = false;
		/** On your team, or you. */
		bool bFriendly = false;
		/** Players with the same one share a section. INDEX_NONE without teams. */
		int32 Team = INDEX_NONE;

		/** What the KDA column shows: kills and a third of assists, less deaths. */
		float GetKda() const { return Kills + Assists / 3.f - Deaths; }
	};

	/**
	 * Team by team: yours first, then the others by most kills. Within a team, best first: most kills, then
	 * fewest deaths, then most assists, then by name.
	 */
	SWEEPSNIPE_API void RankScores(TArray<FScoreLine>& Lines);

	/** Says when the shield bar flashes: while the shield is below LowFraction and not refilling, as the warning sound does. */
	struct SWEEPSNIPE_API FShieldFlash
	{
		bool Update(float ShieldFraction, float LowFraction);

	private:
		float LastFraction = 1.f;
		bool bRecharging = false;
	};
}

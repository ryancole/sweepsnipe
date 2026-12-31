// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Settings/SweepSnipeMatchSettings.h"

/** The parts of a bot that need no world, so they can be tested alone. Angles are degrees, distances centimetres. */
namespace SweepSnipe::Bots
{
	/** How many bots to keep in a match that wants some and has room for a limited number of players. Humans come first. */
	SWEEPSNIPEMATCH_API int32 BotsToKeep(int32 Wanted, int32 Humans, int32 MaxPlayers);

	/**
	 * How many bots each team should have, from "?Bots=": "1v3" says it by team, and a number is shared out so that the teams
	 * are as even as can be with one human on the first. None for anything else.
	 */
	SWEEPSNIPEMATCH_API TArray<int32> ParseTeamBots(const FString& Text, int32 MaxTeamSize);
	SWEEPSNIPEMATCH_API TArray<int32> ShareBots(int32 Count, int32 MaxTeamSize);

	/** "easy", "Normal"... False, leaving Out alone, for anything else. */
	SWEEPSNIPEMATCH_API bool ParseDifficulty(const FString& Text, EBotDifficulty& Out);

	/** An aim along Direction, moved right and up by so many degrees as seen by the player. */
	SWEEPSNIPEMATCH_API FRotator OffsetAim(const FVector& Direction, float RightDegrees, float UpDegrees);

	/**
	 * One frame of turning a view toward a goal that itself moved from OldGoal to Goal: it keeps up with the goal's own
	 * movement and closes what's left quickly at first, then gently, never faster than MaxDegreesPerSecond.
	 */
	SWEEPSNIPEMATCH_API FRotator TurnToward(const FRotator& From, const FRotator& OldGoal, const FRotator& Goal, float MaxDegreesPerSecond, float DeltaSeconds);

	/** The angle between two aims. */
	SWEEPSNIPEMATCH_API float AngleBetween(const FRotator& A, const FRotator& B);

	/** Index of the zoom to use at a distance: 0 unscoped, then one per level. */
	SWEEPSNIPEMATCH_API int32 ZoomFor(float DistanceCm, int32 NumLevels);

	/** The lower launch angle above level that reaches a point Horizontal away and Height above. False if it's out of reach. */
	SWEEPSNIPEMATCH_API bool LaunchPitch(float Horizontal, float Height, float Speed, float Gravity, float& OutDegrees);

	/**
	 * A sweep shot: the aim drags across the target at a steady rate and the trigger is pressed in time for the simulation
	 * tick whose sweep covers the middle. Nothing about it is special to bots; a human does the same with a mouse.
	 */
	struct SWEEPSNIPEMATCH_API FSweepPlan
	{
		/** DegreesPerTick is how far the aim moves in one simulation tick; Side is 1 to sweep rightward, -1 leftward. */
		static FSweepPlan Make(double Now, double TickSeconds, float DegreesPerTick, float Side, float TimingErrorSeconds);

		/** Degrees right of the target to aim at a time. */
		float OffsetAt(double Time) const;
		/** Where it starts, held until then. */
		float StartOffset() const { return -Side * HalfWidth; }
		bool ShouldPress(int64 TickIndex) const { return TickIndex >= PressTick; }
		bool IsOver(double Time) const { return Time > CrossTime + HalfSeconds; }

		/** Press once this tick has run: the shot goes off on the one after it. */
		int64 PressTick = 0;
		double CrossTime = 0.0;
		double HalfSeconds = 0.0;
		float HalfWidth = 0.f;
		float Side = 1.f;
	};

	/**
	 * Where a watched point seems to be. Eyes and hands lag, so it's judged from where the point was a moment ago and how it
	 * was moving then: right for someone running steadily, wrong for a moment after they turn.
	 */
	struct SWEEPSNIPEMATCH_API FTrackedPoint
	{
		void Reset() { Samples.Reset(); }
		void Add(double Time, const FVector& Position);
		FVector Predict(double Time, float LagSeconds) const;

	private:
		struct FSample
		{
			double Time = 0.0;
			FVector Position = FVector::ZeroVector;
		};
		FVector At(double Time) const;

		/** Oldest first. */
		TArray<FSample> Samples;
	};
}

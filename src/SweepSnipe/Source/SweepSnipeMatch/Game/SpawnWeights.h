// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class USweepSnipeMatchSettings;

/**
 * Where to respawn, as in Halo 3, as plain logic so it can be unit tested. Every respawn point starts from the same weight.
 * Opponents near it lately take some away, teammates add some, and the deaths of your side take away a lot that comes
 * back with time. The point with the most weight wins. Walls and lines of sight don't matter. See etc/design/spawning.md.
 */
namespace SweepSnipe
{
	/** What someone near a point does to its weight: all of it within FullCm, falling evenly to nothing at ZeroCm. */
	struct FSpawnInfluence
	{
		float Weight = 0.f;
		float FullCm = 0.f;
		float ZeroCm = 0.f;

		SWEEPSNIPEMATCH_API float At(double DistanceCm) const;
	};

	struct FSpawnParams
	{
		float BaseWeight = 1000.f;
		FSpawnInfluence Enemy;
		FSpawnInfluence Ally;
		FSpawnInfluence Death;
		/** How much of a death's weight comes back per second. */
		float DeathRecoveryPerSecond = 100.f;
		/** How long having been near a point counts. */
		float MemorySeconds = 7.f;

		SWEEPSNIPEMATCH_API static FSpawnParams FromSettings(const USweepSnipeMatchSettings& Settings);
	};

	/** A player, as spawning sees them. Without a team (INDEX_NONE) everyone else is an enemy. */
	struct FSpawnPlayer
	{
		uint32 Id = 0;
		int32 Team = INDEX_NONE;

		bool IsAlly(const FSpawnPlayer& Other) const { return Id != Other.Id && Team != INDEX_NONE && Team == Other.Team; }
		bool IsEnemy(const FSpawnPlayer& Other) const { return Id != Other.Id && !IsAlly(Other); }
	};

	/** Where players have been and died lately. */
	class SWEEPSNIPEMATCH_API FSpawnHistory
	{
	public:
		/** A living player is here now. */
		void AddPresence(const FSpawnPlayer& Player, const FVector& Location, double Time);
		/** A player died here. Where they had been no longer counts, only the death. */
		void AddDeath(const FSpawnPlayer& Player, const FVector& Location, double Time);
		/** Drop what's too old to count. */
		void Prune(double Time, const FSpawnParams& Params);
		/** Someone left. */
		void Forget(uint32 Id);
		void Reset();

		/** A point's weight for a player about to respawn. */
		float Weigh(const FSpawnPlayer& Player, const FVector& Point, double Time, const FSpawnParams& Params) const;

	private:
		struct FEntry
		{
			FSpawnPlayer Player;
			FVector Location;
			double Time;
		};
		TArray<FEntry> Presences;
		TArray<FEntry> Deaths;
	};

	/** The index of the greatest weight, any of them at random when several are equal. INDEX_NONE for none. */
	SWEEPSNIPEMATCH_API int32 PickHeaviest(TConstArrayView<float> Weights, FRandomStream& Random);
}

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SpawnWeights.h"
#include "Settings/SweepSnipeMatchSettings.h"

namespace SweepSnipe
{
	float FSpawnInfluence::At(double DistanceCm) const
	{
		if (DistanceCm <= FullCm)
		{
			return Weight;
		}
		return DistanceCm < ZeroCm ? Weight * float((ZeroCm - DistanceCm) / (ZeroCm - FullCm)) : 0.f;
	}

	FSpawnParams FSpawnParams::FromSettings(const USweepSnipeMatchSettings& Settings)
	{
		const float TileCm = USweepSnipeSettings::Get().WuToCm(Settings.SpawnTileWU);
		const float PlayerFull = Settings.SpawnPlayerFullTiles * TileCm;
		const float PlayerZero = Settings.SpawnPlayerZeroTiles * TileCm;
		FSpawnParams Params;
		Params.BaseWeight = Settings.SpawnBaseWeight;
		Params.Enemy = { Settings.SpawnEnemyWeight, PlayerFull, PlayerZero };
		Params.Ally = { Settings.SpawnAllyWeight, PlayerFull, PlayerZero };
		Params.Death = { Settings.SpawnDeathWeight, Settings.SpawnDeathFullTiles * TileCm, Settings.SpawnDeathZeroTiles * TileCm };
		Params.DeathRecoveryPerSecond = Settings.SpawnDeathRecoveryPerSecond;
		Params.MemorySeconds = Settings.SpawnMemorySeconds;
		return Params;
	}

	void FSpawnHistory::AddPresence(const FSpawnPlayer& Player, const FVector& Location, double Time)
	{
		Presences.Add({ Player, Location, Time });
	}

	void FSpawnHistory::AddDeath(const FSpawnPlayer& Player, const FVector& Location, double Time)
	{
		Presences.RemoveAll([&Player](const FEntry& Entry) { return Entry.Player.Id == Player.Id; });
		Deaths.Add({ Player, Location, Time });
	}

	void FSpawnHistory::Prune(double Time, const FSpawnParams& Params)
	{
		Presences.RemoveAll([&](const FEntry& Entry) { return Time - Entry.Time > Params.MemorySeconds; });
		Deaths.RemoveAll([&](const FEntry& Entry) { return FMath::Abs(Params.Death.Weight) <= Params.DeathRecoveryPerSecond * (Time - Entry.Time); });
	}

	void FSpawnHistory::Forget(uint32 Id)
	{
		const auto IsTheirs = [Id](const FEntry& Entry) { return Entry.Player.Id == Id; };
		Presences.RemoveAll(IsTheirs);
		Deaths.RemoveAll(IsTheirs);
	}

	void FSpawnHistory::Reset()
	{
		Presences.Reset();
		Deaths.Reset();
	}

	float FSpawnHistory::Weigh(const FSpawnPlayer& Player, const FVector& Point, double Time, const FSpawnParams& Params) const
	{
		// Each other player counts once, by the nearest they've been.
		TMap<uint32, TPair<bool, double>> Nearest; // Whether they're an ally, and the distance squared.
		for (const FEntry& Entry : Presences)
		{
			if (Entry.Player.Id == Player.Id || Time - Entry.Time > Params.MemorySeconds)
			{
				continue;
			}
			const double DistanceSquared = FVector::DistSquared(Entry.Location, Point);
			TPair<bool, double>& Known = Nearest.FindOrAdd(Entry.Player.Id, { Player.IsAlly(Entry.Player), DistanceSquared });
			Known.Value = FMath::Min(Known.Value, DistanceSquared);
		}

		float Weight = Params.BaseWeight;
		for (const TPair<uint32, TPair<bool, double>>& Other : Nearest)
		{
			Weight += (Other.Value.Key ? Params.Ally : Params.Enemy).At(FMath::Sqrt(Other.Value.Value));
		}
		for (const FEntry& Entry : Deaths)
		{
			if (!Player.IsEnemy(Entry.Player) && Params.Death.Weight != 0.f)
			{
				// Several deaths in one place add up.
				const float Left = FMath::Clamp(1.f - Params.DeathRecoveryPerSecond * float(Time - Entry.Time) / FMath::Abs(Params.Death.Weight), 0.f, 1.f);
				Weight += Left * Params.Death.At(FVector::Dist(Entry.Location, Point));
			}
		}
		return Weight;
	}

	int32 PickHeaviest(TConstArrayView<float> Weights, FRandomStream& Random)
	{
		int32 Best = INDEX_NONE;
		int32 Equal = 0;
		for (int32 Index = 0; Index < Weights.Num(); ++Index)
		{
			if (Best == INDEX_NONE || Weights[Index] > Weights[Best] + UE_KINDA_SMALL_NUMBER)
			{
				Best = Index;
				Equal = 1;
			}
			else if (FMath::IsNearlyEqual(Weights[Index], Weights[Best], UE_KINDA_SMALL_NUMBER) && Random.RandHelper(++Equal) == 0)
			{
				Best = Index;
			}
		}
		return Best;
	}
}

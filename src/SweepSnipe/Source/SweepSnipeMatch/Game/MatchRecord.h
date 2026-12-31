// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

enum class EWeaponKind : uint8;

/**
 * What each player does in a match between people, for their stats: plain logic, so it can be unit tested. The duel game mode begins one
 * when play does, feeds it kills and shots, and sends it to the match service, which reads it with MatchResult.cs. See
 * etc/design/player-stats.md.
 */
namespace SweepSnipe
{
	enum class EEndedBy : uint8
	{
		/** A team reached the kills to win. */
		Score,
		/** Everyone on a team left, which so lost. */
		Leaving,
	};

	struct SWEEPSNIPEMATCH_API FMatchRecord
	{
		struct FPlayer
		{
			int32 Slot = INDEX_NONE;
			int32 Team = INDEX_NONE;
			/** Their Steam ID. Empty on a server that lets anyone in. */
			FString AccountId;
			/** Before the match was decided, and they haven't come back. They lose, whoever wins. */
			bool bLeft = false;

			int32 Kills = 0;
			/** Teammates they killed, each of which cost their team a point. Not among the kills. */
			int32 FriendlyKills = 0;
			int32 Deaths = 0;
			int32 RifleKills = 0;
			int32 HeadshotKills = 0;
			int32 GrenadeKills = 0;
			int32 RocketKills = 0;
			int32 MeleeKills = 0;
			int32 ShotsFired = 0;
			int32 ShotsHit = 0;

			/** Shots that counted as fired and haven't hit anyone yet. */
			TSet<int32> OpenShots;
		};

		/** Made up when play begins, so that the service knows a result it's sent twice. */
		FGuid Id;
		/** The name of its replay on this server. Empty if there's none. */
		FString Replay;
		FString Map;
		int32 KillsToWin = 0;
		/** Whether it changes ratings: only matchmade ones do. */
		bool bRated = false;
		int32 Seconds = 0;
		EEndedBy EndedBy = EEndedBy::Score;
		/** The team. */
		int32 Winner = INDEX_NONE;
		/** Everyone who has played in it, also those who have left. */
		TArray<FPlayer> Players;

		/** Someone plays from now on. If they were here before, with the same account, they go on where they left off. */
		void Join(int32 Slot, int32 Team, const FString& AccountId);
		/** They're gone, though the match goes on. */
		void Leave(int32 Slot);
		/** Null if nobody has it. */
		FPlayer* Find(int32 Slot) { return Players.FindByPredicate([Slot](const FPlayer& Player) { return Player.Slot == Slot; }); }
		/** Whoever has left with this account. Null if nobody has, or it's empty. */
		const FPlayer* FindLeft(const FString& AccountId) const;
		bool HasWon(const FPlayer& Player) const { return Player.Team == Winner && !Player.bLeft; }

		/** A kill that counted. Killer is a slot, or INDEX_NONE if it was the victim's own doing. */
		void OnKill(int32 KillerSlot, int32 VictimSlot, EWeaponKind Weapon, bool bHead);
		/** A rifle shot during play, before anything it does. */
		void OnShotFired(int32 Slot, int32 ShotId);
		/** It hit someone. Counts once per shot, and also after the match: the winning shot hits just after it's won. */
		void OnShotHit(int32 Slot, int32 ShotId);

		/** The match service only takes matches between people it knows. */
		bool HasAccounts() const { return Players.Num() >= 2 && !Players.ContainsByPredicate([](const FPlayer& Player) { return Player.AccountId.IsEmpty(); }); }

		/** As the match service takes it. */
		FString ToJson() const;
	};
}

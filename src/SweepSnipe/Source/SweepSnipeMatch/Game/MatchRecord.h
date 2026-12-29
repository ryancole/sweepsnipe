// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

enum class EWeaponKind : uint8;

/**
 * What each player does in a duel between two people, for their stats: plain logic, so it can be unit tested. The duel game mode begins one
 * when play does, feeds it kills and shots, and sends it to the match service, which reads it with MatchResult.cs. See
 * etc/design/player-stats.md.
 */
namespace SweepSnipe
{
	enum class EEndedBy : uint8
	{
		/** Someone reached the kills to win. */
		Score,
		/** Someone left, and so lost. */
		Leaving,
	};

	struct SWEEPSNIPEMATCH_API FMatchRecord
	{
		struct FPlayer
		{
			/** Their Steam ID. Empty on a server that lets anyone in. */
			FString AccountId;

			int32 Kills = 0;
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
		/** The winner's slot. */
		int32 Winner = INDEX_NONE;
		/** By slot. */
		FPlayer Players[2];

		/** A kill that counted. Killer is a slot, or INDEX_NONE if it was the victim's own doing. */
		void OnKill(int32 KillerSlot, int32 VictimSlot, EWeaponKind Weapon, bool bHead);
		/** A rifle shot during play, before anything it does. */
		void OnShotFired(int32 Slot, int32 ShotId);
		/** It hit someone. Counts once per shot, and also after the match: the winning shot hits just after it's won. */
		void OnShotHit(int32 Slot, int32 ShotId);

		/** The match service only takes matches between people it knows. */
		bool HasAccounts() const { return !Players[0].AccountId.IsEmpty() && !Players[1].AccountId.IsEmpty(); }

		/** As the match service takes it. */
		FString ToJson() const;
	};
}

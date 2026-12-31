// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Replay/MatchReplay.h"

class FSteamTicket;
class IHttpRequest;

/** What a player did in all their matches. Those with a bot aren't recorded. */
struct FPlayerStats
{
	int64 Matches = 0;
	int64 Wins = 0;
	/** In play. */
	int64 Seconds = 0;
	int64 Kills = 0;
	int64 Deaths = 0;
	int64 RifleKills = 0;
	int64 HeadshotKills = 0;
	int64 GrenadeKills = 0;
	int64 RocketKills = 0;
	int64 MeleeKills = 0;
	/** With the rifle. */
	int64 ShotsFired = 0;
	int64 ShotsHit = 0;
	/** As in chess: beating better players raises it more. The service works it out. */
	int64 Rating = 0;

	bool operator==(const FPlayerStats&) const = default;
};

struct FLeaderboardEntry
{
	/** From 1. Players with the same rating share one. */
	int32 Place = 0;
	/** On Steam. Empty if Steam didn't say. */
	FString Name;
	int64 Rating = 0;
	/** Whether it's this player. */
	bool bYou = false;

	bool operator==(const FLeaderboardEntry&) const = default;
};

/** Everyone's place by rating. */
struct FLeaderboard
{
	/** How many have a place: all who have finished a rated match. */
	int32 Players = 0;
	struct FOwn
	{
		int32 Place = 0;
		int64 Rating = 0;

		bool operator==(const FOwn&) const = default;
	};
	/** This player's place, unless they have none yet. */
	TOptional<FOwn> Own;
	/** Best first. */
	TArray<FLeaderboardEntry> Top;

	bool operator==(const FLeaderboard&) const = default;
};

/** An area of the Earth where the game is played, as the average place of its players. */
struct FGlobeDot
{
	/** In degrees. */
	double Latitude = 0.0;
	double Longitude = 0.0;
	/** How much is played there, from 0 to 1, the busiest area. */
	float Weight = 0.f;
};

struct FGlobeDots
{
	TArray<FGlobeDot> Dots;
};

/** One of this player's matches. */
struct FPastMatch
{
	FGuid Id;
	/** UTC. */
	FDateTime EndedAt;
	/** Its name, as in Drydock. */
	FString Map;
	bool bWon = false;
	/** Everyone on a team left, which so lost. */
	bool bLeft = false;
	/** This player's own. */
	int32 Kills = 0;
	/** The other team's points. */
	int32 OpponentKills = 0;
	/** Their name on Steam. Empty if Steam didn't say, or there were several. */
	FString Opponent;
	/** The points of this player's team. In a duel, their kills. */
	int32 TeamKills = 0;
	/** How many played on this player's team, them included, and on the other. */
	int32 TeamSize = 1;
	int32 Opponents = 1;
	/** Unless it wasn't rated. */
	TOptional<int32> RatingChange;
	/** SweepSnipe::Replay::Version of its replay, or 0 if there's none. */
	int32 ReplayVersion = 0;
	/** This player's own in the replay. */
	int32 Slot = 0;

	bool IsDuel() const { return TeamSize == 1 && Opponents == 1; }
	bool operator==(const FPastMatch&) const = default;
};

/** A clip this player has saved. */
struct FSavedClip
{
	SweepSnipe::Replay::FClip Clip;
	/** Its match's, as in Drydock. */
	FString Map;
	int32 ReplayVersion = 0;
	/** UTC. */
	FDateTime CreatedAt;

	/** A clip never changes once it's saved. */
	bool operator==(const FSavedClip& Other) const { return Clip.Id == Other.Clip.Id; }
};

/** The latest first. */
struct FSavedClips
{
	TArray<FSavedClip> Clips;

	bool operator==(const FSavedClips&) const = default;
};

/** The latest first. */
struct FMatchHistory
{
	TArray<FPastMatch> Matches;

	bool operator==(const FMatchHistory&) const = default;
};

/**
 * Asks the match service for this player's own stats and matches or the leaderboard, proving who they are with a Steam ticket. The service's database
 * sleeps when nobody uses it and takes about a minute to wake up, so this keeps asking for a while. Game thread only.
 */
class SWEEPSNIPE_API FStatsService
{
public:
	/** An empty Error means success. */
	using FOnStats = TFunction<void(const FText& Error, const FPlayerStats& Stats)>;
	using FOnLeaderboard = TFunction<void(const FText& Error, const FLeaderboard& Leaderboard)>;
	using FOnDots = TFunction<void(const FText& Error, const FGlobeDots& Dots)>;
	using FOnHistory = TFunction<void(const FText& Error, const FMatchHistory& History)>;
	using FOnClips = TFunction<void(const FText& Error, const FSavedClips& Clips)>;
	using FOnLink = TFunction<void(const FText& Error, const FString& Link)>;

	FStatsService() = default;
	~FStatsService();
	UE_NONCOPYABLE(FStatsService);

	/** Never answers before it returns. Forgets the request under way, if any. */
	void Get(FOnStats OnDone);
	/** The same for the leaderboard. */
	void GetLeaderboard(FOnLeaderboard OnDone);
	/** The same for where the game is played. */
	void GetDots(FOnDots OnDone);
	/** The same for this player's last matches. */
	void GetHistory(FOnHistory OnDone);
	/** The same for where the replay of one of them is. The link works for a few minutes, for anyone: don't log it. */
	void GetReplayLink(const FGuid& Match, FOnLink OnDone);
	/** This player's clips. Saving or deleting one answers with those there are then. */
	void GetClips(FOnClips OnDone);
	void SaveClip(const SweepSnipe::Replay::FClip& Clip, FOnClips OnDone);
	void DeleteClip(const FGuid& Clip, FOnClips OnDone);
	/** Forget the request under way, if any; its OnDone won't be called. */
	void Cancel();
	bool IsBusy() const { return bool(OnDone); }

	/** Reads the service's answer. False if anything is missing. */
	static bool Parse(const FString& Json, FPlayerStats& OutStats);
	static bool Parse(const FString& Json, FLeaderboard& OutLeaderboard);
	static bool Parse(const FString& Json, FGlobeDots& OutDots);
	static bool Parse(const FString& Json, FMatchHistory& OutHistory);
	static bool Parse(const FString& Json, FSavedClips& OutClips);
	/** What the service is told of a clip. */
	static FString MakeBody(const SweepSnipe::Replay::FClip& Clip);
	/** The link to a replay. */
	static bool Parse(const FString& Json, FString& OutLink);

	/** Between questions while the database wakes. The service takes 30 a minute. */
	double RetrySeconds = 5.0;
	/** How long to keep asking. */
	double GiveUpSeconds = 120.0;

private:
	/** Asks for what's at Path, reads it with Parse and passes it on. */
	template <typename T>
	void Start(const FString& InPath, TFunction<void(const FText& Error, const T& Answer)> InOnDone, const TCHAR* InVerb = TEXT("GET"), const FString& InBody = FString());
	/** With a new ticket each time. */
	void Ask();
	void Send();
	void HandleAnswer(int32 Status, const FString& Content);
	void Reset();
	void Finish(const FText& Error);

	/** Set while there's something to answer. */
	TFunction<void(const FText& Error)> OnDone;
	/** Reads and keeps the service's answer for OnDone. False if it makes no sense. */
	TFunction<bool(const FString& Json)> Read;
	FString Path;
	FString Verb;
	/** JSON. */
	FString Body;
	TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Request;
	TSharedPtr<FSteamTicket> Ticket;
	/** Waiting for the ticket, or to ask again. */
	FTSTicker::FDelegateHandle WaitHandle;
	double GiveUpTime = 0.0;
};

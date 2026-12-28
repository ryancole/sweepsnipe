// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"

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
};

/**
 * Asks the match service for this player's own stats, proving who they are with a Steam ticket. The service's database
 * sleeps when nobody uses it and takes about a minute to wake up, so this keeps asking for a while. Game thread only.
 */
class SWEEPSNIPE_API FStatsService
{
public:
	/** An empty Error means success. */
	using FOnStats = TFunction<void(const FText& Error, const FPlayerStats& Stats)>;

	FStatsService() = default;
	~FStatsService();
	UE_NONCOPYABLE(FStatsService);

	/** Never answers before it returns. */
	void Get(FOnStats OnDone);
	/** Forget the request under way, if any; its OnDone won't be called. */
	void Cancel();
	bool IsBusy() const { return bool(OnDone); }

	/** Reads the service's answer. False if anything is missing. */
	static bool Parse(const FString& Json, FPlayerStats& OutStats);

	/** Between questions while the database wakes. The service takes 30 a minute. */
	double RetrySeconds = 5.0;
	/** How long to keep asking. */
	double GiveUpSeconds = 120.0;

private:
	/** With a new ticket each time. */
	void Ask();
	void Send();
	void HandleAnswer(int32 Status, const FString& Content);
	void Reset();
	void Finish(const FText& Error, const FPlayerStats& Stats = FPlayerStats());

	/** Set while there's something to answer. */
	FOnStats OnDone;
	TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Request;
	TSharedPtr<FSteamTicket> Ticket;
	/** Waiting for the ticket, or to ask again. */
	FTSTicker::FDelegateHandle WaitHandle;
	double GiveUpTime = 0.0;
};

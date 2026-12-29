// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Online/MatchService.h"

class FSteamTicket;
class IHttpRequest;

enum class ESearchStatus : uint8
{
	Searching,
	/** There's an opponent, and a server is starting. */
	Starting,
	/** There's an opponent, but every server is taken. */
	Full,
	/** The match can be joined. */
	Ready,
	/** No server would start. */
	Failed,
	/** Not an answer that makes sense. */
	Invalid,
};

/**
 * Asks the match service for an opponent of about the same rating, proving who this player is with a Steam ticket, and keeps
 * asking until there's a match with them to join. The service forgets a game that stops asking. See etc/design/matchmaking.md.
 * Game thread only.
 */
class SWEEPSNIPE_API FMatchSearch
{
public:
	/** An empty Error means success. */
	using FOnMatch = TFunction<void(const FText& Error, const FMatchInfo& Match)>;

	FMatchSearch() = default;
	~FMatchSearch();
	UE_NONCOPYABLE(FMatchSearch);

	/** Never answers before it returns. */
	void Start(FOnMatch OnDone);
	/** End the search, if any; its OnDone won't be called. */
	void Cancel();
	bool IsBusy() const { return bool(OnDone); }

	/** Of the search under way. */
	ESearchStatus GetStatus() const { return Status; }
	double GetSeconds() const { return IsBusy() ? FPlatformTime::Seconds() - StartTime : 0.0; }

	/** Reads the service's answer. OutId is always set unless it's Invalid, and the match only when it's Ready. */
	static ESearchStatus Parse(const FString& Json, FString& OutId, FMatchInfo& OutMatch);

	/** Between questions. The service takes 120 a minute from one address. */
	double AskSeconds = 2.0;

private:
	/** Start a search at the service, with a new ticket. */
	void Begin();
	void Send(const TCHAR* Verb, const FString& Path);
	void HandleAnswer(int32 Code, const FString& Content);
	void AskAgain();
	/** Tell the service that nobody waits for this search any more. */
	void Drop();
	void Reset();
	void Finish(const FText& Error, const FMatchInfo& Match = FMatchInfo());

	/** Set while there's something to answer. */
	FOnMatch OnDone;
	TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Request;
	TSharedPtr<FSteamTicket> Ticket;
	/** Waiting for the ticket, or to ask again. */
	FTSTicker::FDelegateHandle WaitHandle;
	/** The service's name for the search. Empty until it has answered. */
	FString Id;
	ESearchStatus Status = ESearchStatus::Searching;
	double StartTime = 0.0;
	/** Questions in a row that got no useful answer. */
	int32 Misses = 0;
	/** Times the service has forgotten the search. */
	int32 Restarts = 0;
};

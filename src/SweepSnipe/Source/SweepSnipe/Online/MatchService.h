// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Settings/SweepSnipeSettings.h"

class FSteamTicket;
class IHttpRequest;

/** The bots a match starts with. */
struct FBotOptions
{
	int32 Count = 0;
	EBotDifficulty Difficulty = EBotDifficulty::Normal;
};

/** A match on a dedicated server. */
struct FMatchInfo
{
	/** What others type to join it. */
	FString Code;
	/** "host:port", once its server takes players. */
	FString Address;
};

enum class EMatchStatus : uint8
{
	/** Not a match. */
	Invalid,
	Starting,
	Ready,
	/** Its server couldn't start. */
	Failed,
};

/**
 * Asks the match service (src/MatchService) for dedicated servers: the game never runs a match itself. One request at a
 * time. Its address is USweepSnipeSettings::MatchServiceUrl, EditorMatchServiceUrl when run through the editor's binary, or
 * -MatchService=<url> on the command line. Game thread only.
 *
 * A service on the internet only starts servers for players who prove who they are with a Steam ticket. The game sends one
 * if it can, and the service says if it needed one.
 */
class SWEEPSNIPE_API FMatchService
{
public:
	/** An empty Error means success. */
	using FOnMatch = TFunction<void(const FText& Error, const FMatchInfo& Match)>;

	~FMatchService();

	/** Start a server for a new match. Answers once it takes players. */
	void Create(const FSoftObjectPath& Map, const FBotOptions& Bots, FOnMatch OnDone);
	/** Find a match by its join code, in the usual form. Answers once its server takes players. */
	void Find(const FString& Code, FOnMatch OnDone);
	/** Forget the request under way, if any; its OnDone won't be called. A match it was creating goes too. */
	void Cancel();
	bool IsBusy() const { return bool(OnDone); }

	/** Reads the service's answer. Ready means there's an address that can be joined. */
	static EMatchStatus ParseMatch(const FString& Json, FMatchInfo& OutMatch);
	/** Whether a Steam ticket can be sent there without others reading it on the way. */
	static bool IsPrivate(const FString& Url);

private:
	void Send(const TCHAR* Verb, const FString& Path, const FString& Body = FString());
	void HandleAnswer(int32 Status, const FString& Content);
	/** Ask again in a moment whether the server is ready. */
	void AskAgain();
	void Reset();
	void Finish(const FText& Error, const FMatchInfo& Match = FMatchInfo());

	/** Whether this is about a match of our own, not someone else's. */
	bool bCreating = false;
	/** Set while there's something to answer. */
	FOnMatch OnDone;
	TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Request;
	TSharedPtr<FSteamTicket> Ticket;
	/** Waiting for the ticket, or to ask again. */
	FTSTicker::FDelegateHandle WaitHandle;
	/** The match whose server is starting. */
	FString StartingCode;
	double StartDeadline = 0.0;
	/** Questions in a row that got no useful answer. */
	int32 Misses = 0;
};

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Settings/SweepSnipeSettings.h"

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
	/** "host:port". */
	FString Address;
};

/**
 * Asks the match service (src/MatchService) for dedicated servers: the game never runs a match itself. One request at a
 * time. Its address is USweepSnipeSettings::MatchServiceUrl, or -MatchService=<url> on the command line. Game thread only.
 */
class SWEEPSNIPE_API FMatchService
{
public:
	/** An empty Error means success. */
	using FOnMatch = TFunction<void(const FText& Error, const FMatchInfo& Match)>;

	~FMatchService();

	/** Start a server for a new match. Answers once it takes players. */
	void Create(const FSoftObjectPath& Map, const FBotOptions& Bots, FOnMatch OnDone);
	/** Find a match by its join code, in the usual form. */
	void Find(const FString& Code, FOnMatch OnDone);
	/** Forget the request under way, if any; its OnDone won't be called. */
	void Cancel();
	bool IsBusy() const { return Request.IsValid(); }

	/** Reads the service's answer. False if it isn't a match with an address that can be joined. */
	static bool ParseMatch(const FString& Json, FMatchInfo& OutMatch);

private:
	void Send(const TCHAR* Verb, const FString& Path, const FString& Body, FOnMatch OnDone);

	TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Request;
};

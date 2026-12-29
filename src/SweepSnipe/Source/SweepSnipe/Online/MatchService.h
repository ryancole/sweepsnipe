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
	/** Tells the server who this player is (FMatchService::GetPass). Empty: only a server for testing lets them in. */
	FString Pass;
	/** The service paired its players, so the code is no use to anyone else. */
	bool bMatchmade = false;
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
 * if it can, and the service says if it needed one. For another ticket it gives a pass, which tells a match's server who
 * the player is: the server never gets the ticket itself.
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
	/**
	 * Fill in the pass for a match that's about to be joined, or say why this player can't have one. The pass stays empty if
	 * the service says none is needed, or without a join code, when there's nobody to ask: the server then decides. May
	 * answer before it returns.
	 */
	void GetPass(const FMatchInfo& Match, FOnMatch OnDone);
	/** Forget the request under way, if any; its OnDone won't be called. A match it was creating goes too. */
	void Cancel();
	bool IsBusy() const { return bool(OnDone); }

	/** The service's address, without a slash at the end. */
	static FString GetUrl();
	/** A Steam ticket for the service. Null without Steam, or if others could read it on the way. */
	static TSharedPtr<FSteamTicket> RequestTicket();

	/** Reads the service's answer. Ready means there's an address that can be joined. */
	static EMatchStatus ParseMatch(const FString& Json, FMatchInfo& OutMatch);
	/** Whether a Steam ticket can be sent there without others reading it on the way. */
	static bool IsPrivate(const FString& Url);
	/** Reads a pass from the service's answer. Empty unless it's one that fits in a URL. */
	static FString ParsePass(const FString& Json);

private:
	void Send(const TCHAR* Verb, const FString& Path, const FString& Body = FString());
	void HandleAnswer(int32 Status, const FString& Content);
	/** Send this with a Steam ticket, once there is one. Without if there's none in time. */
	void SendWithTicket(const FString& Path, const FString& Body);
	/** Ask again in a moment whether the server is ready. */
	void AskAgain();
	void Reset();
	void Finish(const FText& Error, const FMatchInfo& Match = FMatchInfo());

	/** Whether this is about a match of our own, not someone else's. */
	bool bCreating = false;
	/** The match to get a pass for, while that's what this is about. */
	TOptional<FMatchInfo> PassMatch;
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

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Engine/EngineBaseTypes.h"
#include "Online/MatchSearch.h"
#include "Online/MatchService.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "SweepSnipeTravelSubsystem.generated.h"

class FSteamLobby;
struct FSteamFriend;
class SLoadingScreen;
class UNetDriver;
struct FWorldContext;

/**
 * Moves this client between the main menu and matches, and covers every map change with the loading screen.
 *
 * The screen goes up when a travel starts (from the menu, or any other way: a command line address, the console, a lost
 * connection) and comes down once the new level can be played: the world has begun play, the match state has replicated
 * and the local player has a pawn or is in the lobby. While LoadMap blocks the game thread, the engine's movie player keeps the same screen
 * animating from its own thread; in the editor, which has no movie player, the screen just holds still.
 *
 * It also waits for the level's shaders to compile, up to a limit: until they have, the engine leaves out what needs them.
 * Only in a packaged game, as the editor's binary doesn't compile them ahead.
 * Not for someone who joins a match being played, though: they're already in it, and could be shot behind the screen.
 *
 * When the host changes the map in the lobby, there's no loading screen: everyone stays connected while it loads (seamless
 * travel), and SLobby stays up and covers it.
 *
 * Matches only ever run on dedicated servers. Hosting one means asking the match service (FMatchService) to start a server
 * for it, then joining that like anyone else. If Steam is there, the host also gets a lobby (FSteamLobby) to invite friends.
 *
 * Failures end up back in the main menu (the game's default map), which shows TakeFailureMessage().
 */
UCLASS()
class SWEEPSNIPE_API USweepSnipeTravelSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Have a server started for a match and join it. */
	void Host(const FSoftObjectPath& Map);

	/**
	 * Search for an opponent of about the same rating, and join the match with them once its server is ready. The player stays
	 * in the menu until then. Hosting, joining or any other travel ends the search.
	 */
	void FindOpponent();
	void StopSearch() { Search.Cancel(); }
	bool IsSearching() const { return Search.IsBusy(); }
	ESearchStatus GetSearchStatus() const { return Search.GetStatus(); }
	double GetSearchSeconds() const { return Search.GetSeconds(); }

	/** Join by join code or server address. Returns false, saying why, if the input can't be either. */
	bool Join(const FString& CodeOrAddress, FText& OutError);

	/** Join the match a Steam lobby belongs to. */
	void JoinSteamLobby(uint64 LobbyId);

	/** Stop trying to host or join. */
	void CancelJoin();

	/** Leave the match for the main menu. It goes on for whoever is left. */
	void ReturnToMainMenu();

	/** The server is about to end the connection, for this reason. */
	void HandleKicked(const FText& Reason) { SetFailure(Reason); }

	/** Why the last match or connection ended, if it failed. Clears it. */
	FText TakeFailureMessage();

	/** The join code of the match this player is in. Empty outside one, if it was joined by address, or if it's matchmade: nobody else can join that. */
	const FString& GetJoinCode() const { return JoinCode; }

	/** Whether Steam friends can be invited to this match. */
	bool CanInvite() const;
	TArray<FSteamFriend> GetOnlineSteamFriends() const;
	bool InviteSteamFriend(uint64 FriendId) const;

	bool IsLoading() const { return bLoading; }

	/** Asks for the player's attention if they're in another window. */
	void FlashWindow() const;

	/** What players call a map, given its package or object path. */
	static FText GetMapTitle(const FString& MapName);

	/** Whether to keep the loading screen up for shaders, after waiting this long for them. */
	static bool ShouldWaitForShaders(uint32 NumCompiling, double WaitedSeconds, double MaxSeconds, bool bPlaying);

	/** "host" or "host:port" to "host:port". False if it can't be a server address. */
	static bool NormalizeAddress(const FString& Input, FString& OutAddress);

private:
	void HandleSeamlessTravel(UWorld* World, const FString& MapName);
	void HandlePreLoadMap(const FWorldContext& Context, const FString& MapName);
	void HandlePostLoadMap(UWorld* World);
	void HandlePrepareMovie();
	void HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type Type, const FString& Error);
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error);

	bool Tick(float DeltaSeconds);
	/** Whether the local player can start playing (or using the menu). */
	bool IsWorldReady() const;
	/** The level is ready: whether its shaders still have to compile. Says so on the screen. */
	bool WaitForShaders(double Now);
	/** Connecting to a server, or waiting to hear which. */
	bool IsConnecting() const;
	bool HasPendingNetGame() const;

	/** Get a pass, which tells the server who this is, then connect. The host also gets a Steam lobby. */
	void Enter(const FMatchInfo& Match, bool bHosting);
	void ConnectTo(const FMatchInfo& Match);
	/** The match service answered. */
	void HandleMatch(const FText& Error, const FMatchInfo& Match, bool bHosting);
	/** There's no server to travel to: back to where we were. */
	void Abort(const FText& Error);

	void BeginLoading(const FText& Title, const FText& Status);
	void EndLoading();
	void SetFailure(const FText& Message);

	TSharedPtr<SLoadingScreen> Screen;
	FTSTicker::FDelegateHandle TickHandle;

	FText LoadingTitle;
	FText LoadingStatus;
	FText FailureMessage;
	FString JoinCode;

	TSharedPtr<FSteamLobby> Steam;
	/** Waiting for Steam to enter a lobby. */
	bool bSteamPending = false;
	FMatchService MatchService;
	FMatchSearch Search;

	bool bLoading = false;
	/** A travel was asked for and its LoadMap hasn't finished. */
	bool bAwaitingMap = false;
	/** The screen is on its way out. */
	bool bFading = false;
	double LoadingStartTime = 0.0;
	/** When the new world finished loading; the player still has to spawn. */
	double MapLoadedTime = 0.0;
	double FadeStartTime = 0.0;
	/** When the wait for shaders began. 0 before it has. */
	double ShaderWaitStartTime = 0.0;
	int32 ReadyFrames = 0;
};

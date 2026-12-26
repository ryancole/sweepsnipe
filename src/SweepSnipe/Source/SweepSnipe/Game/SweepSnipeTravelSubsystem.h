// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Engine/EngineBaseTypes.h"
#include "Settings/SweepSnipeSettings.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "SweepSnipeTravelSubsystem.generated.h"

class FSteamLobby;
struct FSteamFriend;
class SLoadingScreen;
class UNetDriver;
struct FWorldContext;

/** The bots a match starts with. */
struct FBotOptions
{
	int32 Count = 0;
	EBotDifficulty Difficulty = EBotDifficulty::Normal;

	/** As travel options, without the leading question mark. Empty for none. */
	FString ToUrlOptions() const;
};

/**
 * Moves this client between the main menu and matches, and covers every map change with the loading screen.
 *
 * The screen goes up when a travel starts (from the menu, or any other way: a command line address, the console, a lost
 * connection) and comes down once the new level can be played: the world has begun play, the match state has replicated
 * and the local player has a pawn. While LoadMap blocks the game thread, the engine's movie player keeps the same screen
 * animating from its own thread; in the editor, which has no movie player, the screen just holds still.
 *
 * Matches run over one of two transports, chosen per match: Steam (invites, join codes, works across the internet) or
 * plain IP (local network, dedicated servers). Steam matches have a lobby, FSteamLobby, for as long as they last.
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

	/** Play a level on this machine, alone or against bots. */
	void PlayOffline(const FSoftObjectPath& Map, const FBotOptions& Bots = FBotOptions());

	/** Play a level on this machine and let others join, through Steam or by address. Bots make way for them. */
	void Host(const FSoftObjectPath& Map, bool bThroughSteam, const FBotOptions& Bots = FBotOptions());

	/** Join by join code or server address. Returns false, saying why, if the input can't be either. */
	bool Join(const FString& CodeOrAddress, FText& OutError);

	/** Join the match a Steam lobby belongs to. */
	void JoinSteamLobby(uint64 LobbyId);

	/** Steam is running and signed in. */
	bool IsSteamAvailable() const;

	/** Stop trying to join, or to create a Steam match. */
	void CancelJoin();

	/** Leave the match for the main menu. A host leaving ends the match for everyone. */
	void ReturnToMainMenu();

	/** Why the last match or connection ended, if it failed. Clears it. */
	FText TakeFailureMessage();

	/** Where others can reach the match this machine is hosting by address ("192.168.1.5:7777"), else empty. */
	const FString& GetHostAddress() const { return HostAddress; }

	/** The join code of the Steam match this machine is hosting, else empty. */
	const FString& GetJoinCode() const { return JoinCode; }

	/** How others join the match this machine is hosting, for display. Empty when not hosting. */
	FText GetHostInfo() const;

	/** The Steam friends who are online, to invite to the match being hosted. */
	TArray<FSteamFriend> GetOnlineSteamFriends() const;
	bool InviteSteamFriend(uint64 FriendId) const;

	bool IsLoading() const { return bLoading; }

	/** "host" or "host:port" to "host:port". False if it can't be a server address. */
	static bool NormalizeAddress(const FString& Input, FString& OutAddress);

private:
	void HandlePreLoadMap(const FWorldContext& Context, const FString& MapName);
	void HandlePostLoadMap(UWorld* World);
	void HandlePrepareMovie();
	void HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type Type, const FString& Error);
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error);

	bool Tick(float DeltaSeconds);
	/** Whether the local player can start playing (or using the menu). */
	bool IsWorldReady() const;
	/** Connecting to a server, or waiting for Steam. */
	bool IsConnecting() const;
	bool HasPendingNetGame() const;

	void OpenListenServer(const FSoftObjectPath& Map, const FBotOptions& Bots);
	void ConnectTo(const FString& Url);
	/** A Steam step failed before any travel started: back to where we were. */
	void AbortSteam(const FText& Error);
	/** Which net driver the next connection or listen server uses. */
	void UseSteamNetDriver(bool bSteam);

	void BeginLoading(const FText& Title, const FText& Status);
	void EndLoading();
	void SetFailure(const FText& Message);
	void UpdateHostInfo(const UWorld& World);

	TSharedPtr<SLoadingScreen> Screen;
	FTSTicker::FDelegateHandle TickHandle;

	FText LoadingTitle;
	FText LoadingStatus;
	FText FailureMessage;
	FString HostAddress;
	FString JoinCode;

	TSharedPtr<FSteamLobby> Steam;
	/** The net driver class from config, while the Steam one stands in for it. */
	FName DefaultNetDriver;
	/** Waiting for Steam to create or enter a lobby. */
	bool bSteamPending = false;

	bool bLoading = false;
	/** A travel was asked for and its LoadMap hasn't finished. */
	bool bAwaitingMap = false;
	/** The screen is on its way out. */
	bool bFading = false;
	double LoadingStartTime = 0.0;
	/** When the new world finished loading; the player still has to spawn. */
	double MapLoadedTime = 0.0;
	double FadeStartTime = 0.0;
	int32 ReadyFrames = 0;
};

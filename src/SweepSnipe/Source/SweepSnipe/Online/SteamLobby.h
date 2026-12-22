// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FSteamFriend
{
	uint64 Id = 0;
	FString Name;
	/** Playing this game right now. */
	bool bInThisGame = false;
};

/**
 * This player's Steam lobby. A hosted match has one; invites, "Join Game" in the friends list and join codes all lead to
 * it, and its data says where to connect. The game traffic itself goes through the SteamSockets net driver.
 *
 * Talks to Steamworks directly: the engine's session interface can't join a lobby by id, which join codes need. The
 * engine's Steam online subsystem still starts Steam, shuts it down and pumps its callbacks (on its own thread).
 *
 * Without Steam (not running, not signed in, -nosteam, the editor, unsupported platforms) IsAvailable is false and
 * nothing else does anything. Game thread only.
 */
class FSteamLobby
{
public:
	/** An empty Error means success. */
	using FOnCreated = TFunction<void(const FText& Error)>;
	/** On success, Url is what to travel to ("steam.7656...:7777"). */
	using FOnJoined = TFunction<void(const FText& Error, const FString& Url)>;

	FSteamLobby();
	~FSteamLobby();

	/** Steam is running and signed in. */
	bool IsAvailable() const;

	/** Create a lobby. Nobody can enter it until Open. */
	void Create(FOnCreated OnDone);
	/** The match is up: let people in. */
	void Open(int32 Port, const FString& MapName);
	/** Enter someone else's lobby, leaving any current one if that works. */
	void Join(uint64 LobbyId, FOnJoined OnDone);
	/** Leave the lobby and forget any create or join still going on. */
	void Leave();

	/** 0 when not in a lobby. */
	uint64 GetLobbyId() const { return CurrentLobby; }

	/** Friends who are online: those in this game first, then by name. */
	TArray<FSteamFriend> GetOnlineFriends() const;

	/** Invite a friend to the lobby. Steam shows it to them; accepting starts the game if need be. */
	bool Invite(uint64 FriendId) const;

	/** The lobby of an invite the player accepted in Steam, once; 0 if none. */
	uint64 TakeAcceptedInvite();

	/** Completes creates and joins. */
	void Tick();

private:
	struct FImpl;

	void LeaveCurrent();

	TUniquePtr<FImpl> Impl;
	uint64 CurrentLobby = 0;
};

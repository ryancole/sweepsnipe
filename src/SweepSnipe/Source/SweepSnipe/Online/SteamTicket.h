// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Proof of who this player is on Steam, for a service of ours to check with Steam. It's worth something to whoever has it,
 * so never log it. It stops working when this is destroyed: keep it until the service has answered. Game thread only.
 */
class FSteamTicket
{
public:
	/** Ask Steam for a ticket that only the service with this name accepts. Null without Steam (see FSteamLobby). */
	static TSharedPtr<FSteamTicket> Request(const char* Service);
	~FSteamTicket();

	/** Whether Steam has answered. */
	bool IsDone();
	/** In hexadecimal. Empty until it's done, or if Steam refused. */
	const FString& GetHex() const { return Hex; }

private:
	struct FImpl;

	FSteamTicket();

	TUniquePtr<FImpl> Impl;
	FString Hex;
};

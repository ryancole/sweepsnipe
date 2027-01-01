// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UPlayer;

/**
 * The server's end of encrypting the traffic with each player, voices included. Before anything else a player's game says whose
 * key to use, and proves it has that key by using it. The player's end is USweepSnipeGameInstance; the encryption itself is the
 * engine's AESGCMHandlerComponent plugin, and net.AllowEncryption=2 in DefaultEngine.ini makes it refuse whoever goes without.
 */
namespace SweepSnipe::MatchEncryption
{
	/** Answer players from now on. Call it again whenever a match starts on a map. */
	SWEEPSNIPEMATCH_API void Start();

	/** Whether a connection uses this account's key, so that nobody can come in with someone else's pass. */
	SWEEPSNIPEMATCH_API bool IsFrom(const UPlayer* Connection, const FString& Account);
}

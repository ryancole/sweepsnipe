// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Join codes: a Steam lobby id written so it can be read out or typed ("7K3M-Q2XP"). The code is the lobby itself, so
 * joining by code needs no search and works from any region.
 *
 * Matchmaking lobby ids share their top 32 bits, so a code holds the low 32 bits and an 8-bit checksum that catches typos.
 */
namespace SweepSnipe::JoinCode
{
	/** Empty if the id isn't a matchmaking lobby's. */
	SWEEPSNIPE_API FString FromLobby(uint64 LobbyId);

	/** Reads a code, ignoring case, spaces and dashes. False if it isn't one. */
	SWEEPSNIPE_API bool ToLobby(const FString& Code, uint64& OutLobbyId);
}

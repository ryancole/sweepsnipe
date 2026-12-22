// Copyright Epic Games, Inc. All Rights Reserved.

#include "Online/JoinCode.h"

namespace
{
	/** 32 characters, without the easily confused 0/O and 1/I. */
	const TCHAR* Alphabet = TEXT("23456789ABCDEFGHJKLMNPQRSTUVWXYZ");
	constexpr int32 CodeLength = 8;
	constexpr int32 BitsPerCharacter = 5;

	/**
	 * Top half of a matchmaking lobby's CSteamID: public universe (1), chat account type (8), and the lobby and
	 * matchmaking-lobby instance flags (0x60000).
	 */
	constexpr uint64 LobbyIdPrefix = 0x01860000ull << 32;

	uint8 Checksum(uint32 Value)
	{
		// Any mixing will do, but both ends must agree: don't change it between compatible versions.
		uint32 Mixed = Value * 2654435761u;
		Mixed ^= Mixed >> 15;
		return uint8(Mixed ^ (Mixed >> 8) ^ 0x5A);
	}
}

FString SweepSnipe::JoinCode::FromLobby(uint64 LobbyId)
{
	const uint32 Low = uint32(LobbyId);
	if ((LobbyId & 0xFFFFFFFF00000000ull) != LobbyIdPrefix || Low == 0)
	{
		return FString();
	}
	const uint64 Bits = (uint64(Low) << 8) | Checksum(Low);
	FString Code;
	for (int32 Index = CodeLength - 1; Index >= 0; --Index)
	{
		Code.AppendChar(Alphabet[(Bits >> (Index * BitsPerCharacter)) & 31]);
		if (Index == CodeLength / 2)
		{
			Code.AppendChar(TEXT('-'));
		}
	}
	return Code;
}

bool SweepSnipe::JoinCode::ToLobby(const FString& Code, uint64& OutLobbyId)
{
	uint64 Bits = 0;
	int32 Count = 0;
	for (const TCHAR Raw : Code)
	{
		if (Raw == TEXT('-') || FChar::IsWhitespace(Raw))
		{
			continue;
		}
		const TCHAR* Found = FCString::Strchr(Alphabet, FChar::ToUpper(Raw));
		if (!Found || !*Found || ++Count > CodeLength)
		{
			return false;
		}
		Bits = (Bits << BitsPerCharacter) | uint64(Found - Alphabet);
	}
	const uint32 Low = uint32(Bits >> 8);
	if (Count != CodeLength || Low == 0 || Checksum(Low) != uint8(Bits))
	{
		return false;
	}
	OutLobbyId = LobbyIdPrefix | Low;
	return true;
}

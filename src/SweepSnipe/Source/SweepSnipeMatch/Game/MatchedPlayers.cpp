// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/MatchedPlayers.h"

namespace SweepSnipe
{
	FMatchedPlayers::FMatchedPlayers(const FString& Value)
	{
		bAnyone = Value == Anyone;
		if (!bAnyone)
		{
			Value.ParseIntoArray(Accounts, TEXT(","));
		}
	}

	FMatchedPlayers FMatchedPlayers::FromEnvironment()
	{
		return FMatchedPlayers(FPlatformMisc::GetEnvironmentVariable(Variable));
	}

	bool FMatchedPlayers::MayJoin(const FString& Account) const
	{
		return !IsMatchmade() || bAnyone || Accounts.Contains(Account);
	}
}

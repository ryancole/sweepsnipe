// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

namespace SweepSnipe
{
	/**
	 * Who the match service paired for this server's match (src/MatchService/Matchmaker.cs). Only they may join, nobody is the
	 * host, and results are rated. Any other server's match is between whoever has the join code. See etc/design/matchmaking.md.
	 */
	class SWEEPSNIPEMATCH_API FMatchedPlayers
	{
	public:
		/** The environment variable the service puts their Steam IDs in, separated by commas. */
		static constexpr const TCHAR* Variable = TEXT("SWEEPSNIPE_MATCHED_PLAYERS");
		/** In place of the IDs when the service has no Steam key, as nobody has an account then. */
		static constexpr const TCHAR* Anyone = TEXT("anyone");

		/** Not matchmade. */
		FMatchedPlayers() = default;
		explicit FMatchedPlayers(const FString& Value);
		static FMatchedPlayers FromEnvironment();

		bool IsMatchmade() const { return bAnyone || !Accounts.IsEmpty(); }
		/** Whether someone with this account, or none if it's empty, may join. */
		bool MayJoin(const FString& Account) const;

	private:
		TArray<FString> Accounts;
		bool bAnyone = false;
	};
}

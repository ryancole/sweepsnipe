// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Passes tell a match's server who a player is on Steam. The match service checks that with Steam and signs it with a key
 * only it and this server have (src/MatchService/PassSigner.cs), so nobody can make one up or use one from another match.
 */
namespace SweepSnipe::PlayerPass
{
	/** The option a player's pass is in when they join. FMatchService gets it for them. */
	inline constexpr const TCHAR* Option = TEXT("Pass");

	/** This server's key. Empty if it was started without one. */
	SWEEPSNIPEMATCH_API FString GetKey();

	/**
	 * Whether players need a valid pass to come in. Always with a key. Without one nobody can have a pass, so a server that
	 * lost its key takes nobody, unless it was told to take anyone: SWEEPSNIPE_ALLOW_ANYONE=1, or run through the editor.
	 */
	SWEEPSNIPEMATCH_API bool IsRequired(const FString& Key, bool bAllowAnyone);
	SWEEPSNIPEMATCH_API bool IsRequired();

	/** The Steam ID a pass is for, or empty if it isn't valid. */
	SWEEPSNIPEMATCH_API FString Check(const FString& Pass, const FString& Key);

	/** What the traffic with the player who has this Steam ID is encrypted with, which the service gives them with their pass. Empty if it isn't an ID. */
	SWEEPSNIPEMATCH_API TArray<uint8> GetTrafficKey(const FString& Id, const FString& Key);
}

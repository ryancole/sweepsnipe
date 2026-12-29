// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

namespace SweepSnipe
{
	/**
	 * Whether this is the pawn of the person at this machine: for sounds only they hear, their camera and first-person view.
	 * Not APawn::IsLocallyControlled, which is also true of every bot on the server: the editor, when it runs the match, would hear and see for them.
	 */
	inline bool IsLocalHuman(const AActor* Actor)
	{
		const APawn* Pawn = Cast<APawn>(Actor);
		return Pawn && Pawn->IsLocallyControlled() && Cast<APlayerController>(Pawn->GetController());
	}

	/** Whether someone is watching a replay through this pawn's eyes. */
	SWEEPSNIPE_API bool IsWatched(const AActor* Actor);

	/** Whether what's on screen, and heard, is what this pawn sees and hears: in a match the same as IsLocalHuman. What a player hears or sees early, for having pressed the key, needs that instead. */
	inline bool IsFirstPerson(const AActor* Actor)
	{
		return IsLocalHuman(Actor) || IsWatched(Actor);
	}
}

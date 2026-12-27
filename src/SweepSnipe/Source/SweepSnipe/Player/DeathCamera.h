// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class ACorpse;
class APawn;
class UWorld;

/**
 * What a dead player sees until they respawn: the view pulls back out of their eyes and stays centred on their corpse
 * from a fixed angle that the player can't turn. If allowed, it then cuts to the killer, framed the same way. Runs only on the
 * dead player's own client.
 */
class FDeathCamera
{
public:
	/** Start from the eyes at the moment of death. Corpse may be null; Killer is the pawn it may cut to later, or null. */
	void Start(const UWorld& World, const FVector& EyeLocation, const FRotator& EyeRotation, const ACorpse* InCorpse, const APawn* InKiller);

	/** Advance by DeltaSeconds and give this frame's view, on the killer if that's allowed yet. True on the frame it cuts to them. */
	bool Update(const UWorld& World, float DeltaSeconds, bool bMayShowKiller, FVector& OutLocation, FRotator& OutRotation);

private:
	TWeakObjectPtr<const ACorpse> Corpse;
	TWeakObjectPtr<const APawn> Killer;
	FVector EyeLocation = FVector::ZeroVector;
	FRotator EyeRotation = FRotator::ZeroRotator;

	/** The point kept in the middle of the screen. Stays put when what it follows is gone. */
	FVector Focus = FVector::ZeroVector;
	/** The fixed viewing angle. */
	FRotator Angle = FRotator::ZeroRotator;
	float Elapsed = 0.f;
	bool bOnKiller = false;
};

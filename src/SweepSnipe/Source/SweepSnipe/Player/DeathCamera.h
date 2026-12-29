// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class ACorpse;
class UWorld;

/**
 * What a dead player sees until they respawn, as in Halo 3: the view pulls back out of their eyes and stays centred on
 * their corpse, which they can look around. It never shows the killer. Runs only on the dead player's own client.
 * After falling off the map it goes down with the body.
 */
class FDeathCamera
{
public:
	/** Start from the eyes at the moment of death. Corpse may be null. bInFell: they fell off the map. */
	void Start(const UWorld& World, const FVector& EyeLocation, const FRotator& EyeRotation, const ACorpse* InCorpse, bool bInFell = false);

	/** Go round the body by this many degrees. */
	void Turn(float Yaw, float Pitch);

	/** Advance by DeltaSeconds and give this frame's view. */
	void Update(const UWorld& World, float DeltaSeconds, FVector& OutLocation, FRotator& OutRotation);

private:
	TWeakObjectPtr<const ACorpse> Corpse;
	FVector EyeLocation = FVector::ZeroVector;
	FRotator EyeRotation = FRotator::ZeroRotator;

	/** The point kept in the middle of the screen. Stays put when the corpse is gone. */
	FVector Focus = FVector::ZeroVector;
	/** The viewing angle, which the player turns. */
	FRotator Angle = FRotator::ZeroRotator;
	/** How far from the focus the camera was last, walls allowing (cm). */
	double Reach = 0.0;
	float Elapsed = 0.f;
	/** They fell off the map. */
	bool bFell = false;
};

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapons/ItemPickup.h"
#include "LauncherPickup.generated.h"

/** A rocket launcher lying on the map, or dropped by a player who died with it. Someone who has one takes its rockets. */
UCLASS()
class SWEEPSNIPE_API ALauncherPickup : public AItemPickup
{
	GENERATED_BODY()

public:
	ALauncherPickup();

	/** Server: let one with this many rockets fall from Location, on its side. */
	static ALauncherPickup* Drop(UWorld& World, const FVector& Location, float Yaw, const FVector& Velocity, int32 InRockets);

	virtual bool CanTake(const ASweepSnipeCharacter& Player) const override;

protected:
	virtual void Take(ASweepSnipeCharacter& Player) override;
	virtual FSoftObjectPath GetMeshAsset() const override;
	virtual float GetDefaultRespawnSeconds() const override;
	virtual float GetMassKg() const override;
	virtual bool IsDropped() const override { return DroppedRockets > 0; }

private:
	/** Server: in one a player dropped; 0 for one that belongs to the map. */
	int32 DroppedRockets = 0;
};

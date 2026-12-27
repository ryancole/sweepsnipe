// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapons/ItemPickup.h"
#include "GrenadePickup.generated.h"

/** A sticky grenade lying on the map. */
UCLASS()
class SWEEPSNIPE_API AGrenadePickup : public AItemPickup
{
	GENERATED_BODY()

public:
	AGrenadePickup();

	virtual bool CanTake(const ASweepSnipeCharacter& Player) const override;

protected:
	virtual void BeginPlay() override;
	virtual void Take(ASweepSnipeCharacter& Player) override;
	virtual FSoftObjectPath GetMeshAsset() const override;
	virtual float GetDefaultRespawnSeconds() const override;
	virtual float GetMassKg() const override;
};

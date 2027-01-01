// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ReverbSubsystem.generated.h"

class UReverbEffect;
struct FMapReverb;

/**
 * Makes a map sound like the place it is: the engine's reverb, as USweepSnipeSettings::Maps describes it. One for the whole
 * map. How much of a sound goes to it is up to the sound's attenuation (scripts/editor/set_reverb_sends.py). Not created on a
 * dedicated server.
 */
UCLASS()
class SWEEPSNIPE_API UReverbSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	static UReverbEffect* MakeEffect(UObject* Outer, const FMapReverb& Reverb);

private:
	UPROPERTY(Transient)
	TObjectPtr<UReverbEffect> Effect;
};

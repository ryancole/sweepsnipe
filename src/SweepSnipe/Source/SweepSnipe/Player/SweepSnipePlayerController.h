// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "SweepSnipePlayerController.generated.h"

class USweepSnipeInput;

UCLASS()
class SWEEPSNIPE_API ASweepSnipePlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	/** Input actions and mapping, built on first use. */
	USweepSnipeInput* GetInputConfig() const;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(Transient)
	mutable TObjectPtr<USweepSnipeInput> InputConfig;
};

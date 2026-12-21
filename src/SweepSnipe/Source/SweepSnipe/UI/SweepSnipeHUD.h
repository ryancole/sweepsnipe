// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "SweepSnipeHUD.generated.h"

class SSweepSnipeHud;

/** Puts the Slate HUD widget on the local player's viewport. */
UCLASS()
class SWEEPSNIPE_API ASweepSnipeHUD : public AHUD
{
	GENERATED_BODY()

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TSharedPtr<SSweepSnipeHud> Widget;
};

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "SweepSnipeGameInstance.generated.h"

/** Never plays another map than the one asked for: without it, says so in the log and exits with an error. */
UCLASS()
class SWEEPSNIPE_API USweepSnipeGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual void StartGameInstance() override;

	/**
	 * What's wrong with the map on the command line, or empty. Name is a map, with any options, or an address to join;
	 * empty when there's none, which only the game may do: it starts at the main menu.
	 */
	static FString FindMapProblem(const FString& Name, bool bServer);
};

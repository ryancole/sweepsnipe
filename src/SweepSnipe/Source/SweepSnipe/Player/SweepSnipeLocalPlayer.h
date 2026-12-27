// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/LocalPlayer.h"
#include "SweepSnipeLocalPlayer.generated.h"

/** The person at this machine. Others see their Steam name; the engine would send the computer's. */
UCLASS()
class SWEEPSNIPE_API USweepSnipeLocalPlayer : public ULocalPlayer
{
	GENERATED_BODY()

public:
	/** Sent to the server when joining. Without Steam it's empty, and the server calls them "Player" and a number. */
	virtual FString GetNickname() const override;

	/** Makes a name fit to send: it goes in a URL, whose options start with a question mark, and the server keeps 20 characters. */
	static FString CleanName(const FString& Name);
};

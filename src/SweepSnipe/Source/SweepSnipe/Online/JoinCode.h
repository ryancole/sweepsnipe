// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** Join codes: what the match service calls a match, short enough to read out or type ("7K3M-Q2XP"). */
namespace SweepSnipe::JoinCode
{
	/** Reads a code as typed, ignoring case, spaces and dashes, and writes it the usual way. False if it isn't one. */
	SWEEPSNIPE_API bool Normalize(const FString& Text, FString& OutCode);
}

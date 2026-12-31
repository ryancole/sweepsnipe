// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "BotDifficulty.generated.h"

/** How well a bot plays. The lobby shows it; what it means is the server's business (FBotSkill, in SweepSnipeMatch). */
UENUM(BlueprintType)
enum class EBotDifficulty : uint8
{
	Easy,
	Normal,
	Hard,
};

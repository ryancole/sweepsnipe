// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "IpNetDriver.h"
#include "SweepSnipeNetDriver.generated.h"

/**
 * The engine's network driver, but the server only passes on voices that come from who they say. The engine believes the
 * speaker's id in the packet, which a modified client can change. Set as the GameNetDriver in DefaultEngine.ini.
 */
UCLASS(Transient, Config = Engine)
class USweepSnipeNetDriver : public UIpNetDriver
{
	GENERATED_BODY()

public:
	virtual void ReplicateVoicePacket(TSharedPtr<FVoicePacket> VoicePacket, UNetConnection* CameFromConn) override;
};

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Online/SweepSnipeNetDriver.h"
#include "Engine/NetConnection.h"
#include "Net/VoiceDataCommon.h"
#include "Player/PlayerVoiceComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeNetDriver, Log, All);

void USweepSnipeNetDriver::ReplicateVoicePacket(TSharedPtr<FVoicePacket> VoicePacket, UNetConnection* CameFromConn)
{
	// Without a connection it's this machine's own.
	if (CameFromConn && !(VoicePacket && SweepSnipe::Voice::IsFrom(VoicePacket->GetSender().Get(), CameFromConn->PlayerController)))
	{
		// Verbose, as a client can send as many as it likes.
		UE_LOG(LogSweepSnipeNetDriver, Verbose, TEXT("Dropped a voice packet from %s that isn't theirs"), *CameFromConn->LowLevelGetRemoteAddress(true));
		return;
	}
	Super::ReplicateVoicePacket(VoicePacket, CameFromConn);
}

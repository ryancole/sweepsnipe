// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "SweepSnipeGameInstance.generated.h"

/**
 * Never plays another map than the one asked for: without it, says so in the log and exits with an error. Also has the key that
 * encrypts this player's traffic with the match's server, whose own end is SweepSnipeMatch/Online/MatchEncryption.
 */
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

	/** For the next server this player joins, and for joining it again. In hexadecimal; empty for a server that doesn't encrypt. */
	void SetTrafficKey(const FString& Hex);

	/** The server is ready to encrypt. */
	virtual void ReceivedNetworkEncryptionAck(const FOnEncryptionKeyResponse& Delegate) override;
	/** This player has no key: whether to go on without is up to the server. */
	virtual EEncryptionFailureAction ReceivedNetworkEncryptionFailure(UNetConnection* Connection) override;

private:
	TArray<uint8> TrafficKey;
};

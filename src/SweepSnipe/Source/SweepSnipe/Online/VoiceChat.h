// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "VoiceChat.generated.h"

class APlayerController;

UENUM()
enum class EVoiceMode : uint8
{
	/** Sends whenever the player speaks. */
	OpenMic,
	PushToTalk,
	/** Neither heard nor hearing anyone, with the microphone closed. */
	Off,
};

/** What this player chose, kept in their GameUserSettings.ini. */
UCLASS(Config = GameUserSettings)
class SWEEPSNIPE_API UVoiceChatSettings : public UObject
{
	GENERATED_BODY()

public:
	static EVoiceMode GetMode() { return GetDefault<UVoiceChatSettings>()->Mode; }
	static void SetMode(EVoiceMode NewMode);
	/** For a menu row. */
	static FText GetModeText();

private:
	UPROPERTY(Config)
	EVoiceMode Mode = EVoiceMode::OpenMic;
};

/**
 * The local player's end of voice chat: opens the microphone while they're in a match, as their settings say. The engine's
 * voice interface records, compresses and sends; the server passes it on to those who can hear it
 * (ASweepSnipePlayerController::IsPlayerMuted), and UPlayerVoiceComponent places it where they are.
 */
class FVoiceChat
{
public:
	/** Every frame, from the local player's controller. */
	void Update(APlayerController& Player);
	/** Also has to come before the player's world goes. */
	void Stop(APlayerController& Player);

	void SetTalkKey(bool bDown) { bTalkKey = bDown; }

	/** Starts what someone is saying afresh, for when it began before their player state was here to place it. */
	static void Restart(UWorld* World, const FUniqueNetId& Speaker);

	/** Speech is going out right now. */
	bool IsSending() const { return bOn && bSending; }

private:
	void Start(APlayerController& Player);

	bool bOn = false;
	bool bUnavailable = false;
	bool bTalkKey = false;
	bool bSending = false;
	/** Unset until it has been opened or closed since Start. */
	TOptional<bool> MicOpen;
	FDelegateHandle TalkingHandle;
};

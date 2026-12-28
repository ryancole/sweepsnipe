// Copyright Epic Games, Inc. All Rights Reserved.

#include "Online/VoiceChat.h"
#include "Engine/World.h"
#include "Game/SweepSnipeGameState.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "Interfaces/VoiceInterface.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "Player/KeyBinds.h"
#include "Player/PlayerVoiceComponent.h"
#include "Player/SweepSnipePlayerController.h"
#include "UObject/UObjectHash.h"

#define LOCTEXT_NAMESPACE "SweepSnipeVoice"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeVoice, Log, All);

namespace
{
	/**
	 * The engine only processes voice while there's an online session, so there's one on this machine that nobody else sees.
	 * Not NAME_GameSession, which would change what the engine does on a disconnect.
	 */
	const FName VoiceSession(TEXT("SweepSnipeVoice"));

	/**
	 * The voice engine makes a component in the world for each speaker, outside any actor. It drops them once another level
	 * has loaded, which is too late in seamless travel: the world has gone by then, and they crash the game.
	 */
	void DestroyPlayback(const UWorld* World)
	{
		const UClass* Class = FindObject<UClass>(nullptr, TEXT("/Script/OnlineSubsystemUtils.VoipListenerSynthComponent"));
		if (!ensure(Class))
		{
			return;
		}
		TArray<UObject*> Components;
		GetObjectsOfClass(Class, Components, false, RF_ClassDefaultObject, EInternalObjectFlags::Garbage);
		for (UObject* Object : Components)
		{
			UActorComponent* Component = CastChecked<UActorComponent>(Object);
			if (Component->GetWorld() == World)
			{
				Component->DestroyComponent();
			}
		}
	}
}

void UVoiceChatSettings::SetMode(EVoiceMode NewMode)
{
	UVoiceChatSettings* Settings = GetMutableDefault<UVoiceChatSettings>();
	Settings->Mode = NewMode;
	Settings->SaveConfig();
}

FText UVoiceChatSettings::GetModeText()
{
	switch (GetMode())
	{
	case EVoiceMode::PushToTalk: return FText::Format(LOCTEXT("PushToTalk", "Hold {0} to talk"), UKeyBinds::Get().GetKeyText(EKeyBind::Talk));
	case EVoiceMode::Off: return LOCTEXT("Off", "Off");
	default: return LOCTEXT("OpenMic", "Open mic");
	}
}

void FVoiceChat::Update(APlayerController& Player)
{
	const EVoiceMode Mode = UVoiceChatSettings::GetMode();
	const bool bWanted = Mode != EVoiceMode::Off && Player.GetNetMode() == NM_Client && Player.PlayerState;
	if (bWanted && !bOn && !bUnavailable)
	{
		Start(Player);
	}
	else if (!bWanted && bOn)
	{
		Stop(Player);
		if (ASweepSnipePlayerController* Controller = Cast<ASweepSnipePlayerController>(&Player))
		{
			Controller->Server_SetHearsVoice(false);
		}
	}
	if (!bOn)
	{
		return;
	}
	const bool bOpen = Mode == EVoiceMode::OpenMic || bTalkKey;
	if (MicOpen != bOpen)
	{
		MicOpen = bOpen;
		if (bOpen)
		{
			Player.StartTalking();
		}
		else
		{
			Player.StopTalking();
		}
	}
}

void FVoiceChat::Start(APlayerController& Player)
{
	const IOnlineSubsystem* Online = Online::GetSubsystem(Player.GetWorld());
	const IOnlineSessionPtr Sessions = Online ? Online->GetSessionInterface() : nullptr;
	const IOnlineVoicePtr Voice = Online ? Online->GetVoiceInterface() : nullptr;
	// Creating the session also finds the microphone. Without one, others can still be heard.
	if (!Sessions || !Voice || (!Sessions->GetNamedSession(VoiceSession) && !Sessions->CreateSession(0, VoiceSession, FOnlineSessionSettings())))
	{
		UE_LOG(LogSweepSnipeVoice, Warning, TEXT("Voice chat isn't available"));
		bUnavailable = true;
		return;
	}
	// Only for this player: nobody else stays registered with the voice interface.
	TalkingHandle = Voice->AddOnPlayerTalkingStateChangedDelegate_Handle(FOnPlayerTalkingStateChangedDelegate::CreateLambda([this](FUniqueNetIdRef, bool bTalking)
	{
		bSending = bTalking;
	}));
	bOn = true;
	bSending = false;
	MicOpen.Reset();
	if (ASweepSnipePlayerController* Controller = Cast<ASweepSnipePlayerController>(&Player))
	{
		Controller->Server_SetHearsVoice(true);
	}
	UE_LOG(LogSweepSnipeVoice, Log, TEXT("Voice chat is on"));
}

void FVoiceChat::Restart(UWorld* World, const FUniqueNetId& Speaker)
{
	const IOnlineSubsystem* Online = Online::GetSubsystem(World);
	if (const IOnlineVoicePtr Voice = Online ? Online->GetVoiceInterface() : nullptr)
	{
		// Forgetting them drops the sound, and the next packet makes another. It only forgets those it knows.
		Voice->RegisterRemoteTalker(Speaker);
		Voice->UnregisterRemoteTalker(Speaker);
	}
}

void FVoiceChat::Stop(APlayerController& Player)
{
	if (!bOn)
	{
		return;
	}
	bOn = false;
	bSending = false;
	if (const IOnlineSubsystem* Online = Online::GetSubsystem(Player.GetWorld()))
	{
		if (const IOnlineVoicePtr Voice = Online->GetVoiceInterface())
		{
			Voice->ClearOnPlayerTalkingStateChangedDelegate_Handle(TalkingHandle);
		}
		if (const IOnlineSessionPtr Sessions = Online->GetSessionInterface())
		{
			Sessions->DestroySession(VoiceSession); // Closes the microphone.
		}
	}
	// The voice interface stops with the session, so it won't end any of this itself.
	if (const AGameStateBase* State = Player.GetWorld()->GetGameState())
	{
		for (const APlayerState* Other : State->PlayerArray)
		{
			if (const ASweepSnipePlayerState* Speaker = Cast<ASweepSnipePlayerState>(Other))
			{
				Speaker->GetVoice()->Silence();
			}
		}
	}
	DestroyPlayback(Player.GetWorld()); // Also of those who have gone quiet, or left.
	UE_LOG(LogSweepSnipeVoice, Log, TEXT("Voice chat is off"));
}

#undef LOCTEXT_NAMESPACE

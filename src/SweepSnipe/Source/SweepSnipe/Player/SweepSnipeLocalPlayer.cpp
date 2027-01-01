// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/SweepSnipeLocalPlayer.h"
#include "Online/SteamLobby.h"
#include "Settings/PlayerSettings.h"

namespace
{
	/** What AGameModeBase::InitNewPlayer keeps of a name. */
	constexpr int32 MaxNameLength = 20;
}

void USweepSnipeLocalPlayer::PlayerAdded(UGameViewportClient* InViewportClient, FPlatformUserId InUserId)
{
	Super::PlayerAdded(InViewportClient, InUserId);
	UPlayerSettings::Get().ApplyVolume();
	UPlayerSettings::Get().ApplyBinaural();
}

FString USweepSnipeLocalPlayer::GetNickname() const
{
	const FString Name = CleanName(FSteamLobby::GetPlayerName());
	return Name.IsEmpty() ? TEXT("Player") : Name; // Left empty, the server would show only a number.
}

FString USweepSnipeLocalPlayer::CleanName(const FString& Name)
{
	FString Clean;
	for (const TCHAR Char : Name)
	{
		if (Char >= 0x20 && Char != 0x7F && Char != TEXT('?') && Char != TEXT('#'))
		{
			Clean += Char;
		}
	}
	Clean.TrimStartAndEndInline();
	Clean.LeftInline(MaxNameLength);
	if (!Clean.IsEmpty() && StringConv::IsHighSurrogate(Clean[Clean.Len() - 1]))
	{
		Clean.LeftChopInline(1); // Not half an emoji.
	}
	return Clean;
}

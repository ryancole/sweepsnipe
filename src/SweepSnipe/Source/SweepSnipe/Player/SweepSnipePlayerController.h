// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Effects/Announcer.h"
#include "Game/BotDifficulty.h"
#include "GameFramework/PlayerController.h"
#include "Online/VoiceChat.h"
#include "Settings/SweepSnipeSettings.h"
#include "SweepSnipePlayerController.generated.h"

class ASweepSnipeGameState;
class ASweepSnipePlayerState;
class SLobby;
class SPauseMenu;
class USweepSnipeInput;

UCLASS()
class SWEEPSNIPE_API ASweepSnipePlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ASweepSnipePlayerController();

	/** Input actions and mapping, built on first use. */
	USweepSnipeInput* GetInputConfig() const;

	/** The score screen's key is held. */
	bool AreScoresShown() const { return bScoresShown; }

	void Leave();

	/** The view without a pawn. Between a dead pawn and its replacement, holds what the death camera last showed. */
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

	virtual void PlayerTick(float DeltaTime) override;

	/** In the lobby: whether this player wants the match to start. Does nothing outside it. */
	UFUNCTION(Server, Reliable)
	void Server_SetReady(bool bReady);

	/** In the lobby, from the host: play on another map, given its package. Does nothing otherwise. */
	UFUNCTION(Server, Reliable)
	void Server_ChangeMap(const FString& Map);

	/** In the lobby: change sides, if there's room and it isn't a matchmade match. */
	UFUNCTION(Server, Reliable)
	void Server_SetTeam(int32 Team);

	/** In the lobby, from the host: how many bots a team has, as far as there's room beside its humans. */
	UFUNCTION(Server, Reliable)
	void Server_SetBots(int32 Team, int32 Count);

	/** In the lobby, from the host. */
	UFUNCTION(Server, Reliable)
	void Server_SetBotDifficulty(EBotDifficulty Difficulty);

	/** In the lobby, from the host. 0 for a number that goes by the size of the teams. */
	UFUNCTION(Server, Reliable)
	void Server_SetKillsToWin(int32 Kills);

	/** From this player's voice chat, once it can play what others say. */
	UFUNCTION(Server, Reliable)
	void Server_SetHearsVoice(bool bHears);

	/** The talk key, from the game or a menu. Only matters with push to talk. */
	void SetTalkKey(bool bDown) { VoiceChat.SetTalkKey(bDown); }
	/** Whether this player hears them talk, or is talking themselves. */
	bool IsTalking(const ASweepSnipePlayerState& Who) const;

	/** On the server, also for those too far away to be heard: it doesn't pass on what they say. */
	virtual bool IsPlayerMuted(const FUniqueNetId& PlayerId) override;
	/** Whether the microphone is open is the player's choice, not the server's. */
	virtual void ClientEnableNetworkVoice_Implementation(bool bEnable) override {}

	/** When the map changes with everyone connected, voice chat ends here, and the player's next controller starts it again. */
	virtual void PreClientTravel(const FString& PendingURL, ETravelType TravelType, bool bIsSeamlessTravel) override;

	/** Here, on this player's machine: the announcer says one of its lines, and only they hear it. Announce is for something they did, and waits for the noise of it to pass. */
	void Announce(EAnnouncement What);
	void AnnounceNow(EAnnouncement What) { Announce(What, 0.f); }
	/** The same from the server, which knows what a kill was. */
	UFUNCTION(Client, Reliable)
	void Client_Announce(EAnnouncement What);
	/** What the announcer last said to them, if anything. */
	TOptional<EAnnouncement> GetLastAnnouncement() const { return LastAnnouncement; }

	/** The main menu says why. */
	virtual void ClientWasKicked_Implementation(const FText& KickReason) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;

private:
	void Announce(EAnnouncement What, float DelaySeconds);
	void ShowScores() { bScoresShown = true; }
	void HideScores() { bScoresShown = false; }
	void OpenMenu();
	void CloseMenu();
	/** Shows the lobby screen while the match state says that's where everyone is. */
	void UpdateLobby();
	/** Tells the player with a sound, and a flash of the window if they're elsewhere, who joins, who gets ready and that the match starts. */
	void AlertInLobby();
	void Alert(const FSoftObjectPath& Sound);
	/** The match state, if this player may change the match now. */
	ASweepSnipeGameState* GetStateToChange() const;
	/** After a map change this controller replaces the player's old one, which the server only then removes: the lobby stays on screen, and the rest moves along. */
	void TakeOverFrom(ASweepSnipePlayerController& Old);
	/** The mouse and keyboard work a menu, or the game again. */
	void FocusMenu(const TSharedRef<SWidget>& Widget);
	void FocusGame();
	void RemoveWidget(const TSharedPtr<SWidget>& Widget) const;

	void StartTalkKey() { SetTalkKey(true); }
	void StopTalkKey() { SetTalkKey(false); }

	FVoiceChat VoiceChat;
	/** Server: see Server_SetHearsVoice. */
	bool bHearsVoice = false;

	TSharedPtr<SPauseMenu> Menu;
	TSharedPtr<SLobby> Lobby;
	bool bScoresShown = false;
	/** Another has taken over from this one, which still ticks until the server removes it. */
	bool bReplaced = false;
	/** On the way to another map, where another takes over. */
	bool bLeavingMap = false;

	/** The IDs of the other humans there have been in this lobby. Unset before the first look. */
	TOptional<TSet<int32>> OthersInLobby;
	/** How many of them are ready. */
	int32 OthersReady = 0;
	TOptional<EAnnouncement> LastAnnouncement;
	FAnnouncer Announcer;
	/** Set while the game is heard without the focus: what to go back to. */
	TOptional<float> UnfocusedVolume;

	UPROPERTY(Transient)
	mutable TObjectPtr<USweepSnipeInput> InputConfig;
};

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "Game/BotDifficulty.h"
#include "Game/DuelPhase.h"
#include "Replay/MatchReplay.h"
#include "Settings/SweepSnipeSettings.h"
#include "SweepSnipeGameState.generated.h"

class ASweepSnipePlayerState;
class UPlayerVoiceComponent;

/** Something the server told everyone, such as who joined. */
struct FServerMessage
{
	FText Text;
	/** World time here when it arrived. */
	double Time = 0.0;
};

/** How a match ended. */
USTRUCT()
struct FDuelResult
{
	GENERATED_BODY()

	/** The players' names, if there was one on each side. Else they're empty, and WinnerTeam says who won. */
	UPROPERTY()
	FString Winner;

	UPROPERTY()
	FString Loser;

	UPROPERTY()
	int8 WinnerTeam = INDEX_NONE;

	UPROPERTY()
	int32 WinnerKills = 0;

	UPROPERTY()
	int32 LoserKills = 0;

	bool IsSet() const { return WinnerKills > 0; }
};

/** Match state everyone sees. Without scoring it stays in play; the duel game mode drives it through a match. */
UCLASS()
class SWEEPSNIPE_API ASweepSnipeGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreReplicationForReplay(IRepChangedPropertyTracker& ChangedPropertyTracker) override;
	/** In a replay, by where it is: the engine's estimate takes a while to be right after a jump in time. */
	virtual double GetServerWorldTimeSeconds() const override;

	/** Whether players may fire right now. Always true without scoring; in a duel, only in play. */
	bool IsCombatAllowed() const;
	static bool IsCombatAllowed(const UWorld* World);

	/** Players move as the engine has it, without inertia, to compare the two (ss.StockMovement). */
	bool IsStockMovement() const { return bStockMovement; }
	/** Server only. */
	void SetStockMovement(bool bNewStockMovement) { bStockMovement = bNewStockMovement; }

	bool IsDuel() const { return bIsDuel; }
	/** Players are gathering for a match: nobody has a pawn, and SLobby is on screen. */
	bool IsInLobby() const { return bIsDuel && GetDuelPhase() == SweepSnipe::EDuelPhase::Lobby; }
	SweepSnipe::EDuelPhase GetDuelPhase() const { return static_cast<SweepSnipe::EDuelPhase>(DuelPhase); }
	/** Seconds left in a timed phase (countdown, match over), or for whoever keeps the others waiting in the lobby; 0 if nobody does. */
	float GetPhaseTimeLeft() const;
	/** Everyone hears everyone: before and after a match. During one, a voice only carries so far. */
	bool IsVoiceForEveryone() const { return IsInLobby() || (bIsDuel && GetDuelPhase() == SweepSnipe::EDuelPhase::MatchOver); }
	/** Seconds since play began in the match. Stops when the match is won; 0 before it starts. */
	float GetMatchSeconds() const;
	int32 GetKillsToWin() const { return KillsToWin; }
	/** The team that won, during MatchOver, else INDEX_NONE. */
	int32 GetWinnerTeam() const { return WinnerSlot; }
	/** Its kills, less one for each teammate they killed. */
	int32 GetTeamScore(int32 Team) const;
	/** Everyone on a team, by slot. */
	TArray<const ASweepSnipePlayerState*> GetTeamPlayers(int32 Team) const;
	/** Someone has a teammate. If not, it's a duel. */
	bool HasTeammates() const;
	/** Such as "Red team". */
	static FText GetTeamText(int32 Team);

	/** The match service paired the players: nobody else can join, there's no host, and it's rated. */
	bool IsMatchmade() const { return bMatchmade; }
	/** Server only. */
	void SetMatchmade(bool bNewMatchmade) { bMatchmade = bNewMatchmade; }

	/** The last match played here, until the next begins. */
	const FDuelResult& GetLastResult() const { return LastResult; }
	/** Server only. */
	void SetLastResult(const FDuelResult& Result) { LastResult = Result; }

	/** What the host has set. 0 kills for a number that goes by the size of the teams. */
	int32 GetHostKillsToWin() const { return HostKillsToWin; }
	int32 GetWantedBots(int32 Team) const { return Team >= 0 && Team < SweepSnipe::NumTeams ? WantedBots[Team] : 0; }
	EBotDifficulty GetBotDifficulty() const { return BotDifficulty; }
	/** Server only. */
	void SetHostKillsToWin(int32 Kills);
	void SetWantedBots(int32 Team, int32 Count);
	void SetBotDifficulty(EBotDifficulty Difficulty);

	/** Server: the host asked for this in the lobby. The game mode, which this module doesn't know, listens. */
	TDelegate<void(const FPlayableMap&)> OnMapRequested;
	TDelegate<void(int32 /*Team*/, int32 /*Count*/)> OnBotsRequested;
	TDelegate<void(EBotDifficulty)> OnBotDifficultyRequested;
	/** 0 to go by the size of the teams. */
	TDelegate<void(int32)> OnKillsToWinRequested;
	/** Server: a player asked for it, for themselves. */
	TDelegate<void(AController&, int32 /*Team*/)> OnTeamRequested;

	/** Server: publish the duel's state. */
	void SetDuelState(const SweepSnipe::FDuelStatus& Status);

	/** Server: a line of text for everyone's HUD. Made with LOCTEXT and FText::Format, it's shown in each player's own language. */
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_ServerMessage(const FText& Text);

	/** The last few, oldest first. Players don't get any from before they're in, so not that they joined themselves. */
	static constexpr int32 MaxServerMessages = 5;
	const TArray<FServerMessage>& GetServerMessages() const { return ServerMessages; }

private:
	TArray<FServerMessage> ServerMessages;

	UPROPERTY(Replicated)
	bool bIsDuel = false;

	/** Everyone has to agree on it, or the server corrects every move. */
	UPROPERTY(Replicated)
	bool bStockMovement = false;

	UPROPERTY(Replicated)
	bool bMatchmade = false;

	UPROPERTY(Replicated)
	uint8 DuelPhase = uint8(SweepSnipe::EDuelPhase::Playing);

	/** Server world time when the current timed phase ends. */
	UPROPERTY(Replicated)
	double PhaseEndServerTime = 0.0;

	/** Server world times when play begins in the match and when the match was won. */
	UPROPERTY(Replicated)
	double MatchStartServerTime = 0.0;

	UPROPERTY(Replicated)
	double MatchEndServerTime = 0.0;

	UPROPERTY(Replicated)
	int32 KillsToWin = 0;

	/** The winning team. It has kept the name from when every match was a duel, so that replays from then still have it. */
	UPROPERTY(Replicated)
	int8 WinnerSlot = INDEX_NONE;

	/** Replays from before there were teams don't have these. */
	static constexpr int32 NoScore = MIN_int32;

	UPROPERTY(Replicated)
	int32 TeamScores[SweepSnipe::NumTeams] = { NoScore, NoScore };

	UPROPERTY(Replicated)
	int32 HostKillsToWin = 0;

	UPROPERTY(Replicated)
	int32 WantedBots[SweepSnipe::NumTeams] = {};

	UPROPERTY(Replicated)
	EBotDifficulty BotDifficulty = EBotDifficulty::Normal;

	UPROPERTY(Replicated)
	FDuelResult LastResult;

	/** Only replays get this: the server's world time as the replay begins. 0 until then. */
	UPROPERTY(Replicated)
	double ReplayStartServerTime = 0.0;
};

/** A player's team (which also picks the end they start at), their slot, whether they're ready, and their kills, deaths and assists. APlayerState's score is the kills. */
UCLASS()
class SWEEPSNIPE_API ASweepSnipePlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	ASweepSnipePlayerState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** What others hear them say. */
	UPlayerVoiceComponent* GetVoice() const { return Voice; }

	/** Which player of the match they are, for replays and results: a number nobody else has, from 0. INDEX_NONE while they're on their way in or out. */
	int32 GetDuelSlot() const { return DuelSlot; }
	void SetDuelSlot(int32 Slot) { DuelSlot = int8(Slot); }

	/** 0, red, or 1, blue. INDEX_NONE without teams. In a duel, each is a team of one. */
	int32 GetTeam() const { return Team != INDEX_NONE || DuelSlot >= SweepSnipe::NumTeams ? Team : DuelSlot; } // Replays from before there were teams only have the slot, which was the same.
	/** Server only. */
	void SetTeam(int32 NewTeam);
	/** Whether they're on the same side. Not of oneself, nor without teams. */
	bool IsTeammate(const APlayerState* Other) const;
	/** The same of whoever controls or controlled these pawns. */
	static bool AreTeammates(const AActor* One, const AActor* Other);

	/** In the lobby: wants the match to start. Bots always do. */
	bool IsReady() const { return bReady || IsABot(); }
	/** Server only. */
	void SetReady(bool bNewReady);

	/** The match is moving to another map and they haven't loaded it yet. */
	bool IsChangingMap() const { return bChangingMap; }
	/** Server only. */
	void SetChangingMap(bool bNewChangingMap);

	/** The one who may change the match in the lobby: whoever has been here longest. Never a bot. */
	bool IsHost() const { return bHost; }
	/** Server only. */
	void SetHost(bool bNewHost);

	/** Server only: their Steam ID, confirmed by the match service. Empty for bots, and for anyone on a server that lets anyone in, for testing. This is their account: names can change, and anyone can claim one. */
	const FString& GetAccountId() const { return AccountId; }
	void SetAccountId(const FString& Id) { AccountId = Id; }

	/** How good they are, for the lobby to show with their rank (FPlayerRank). Not set for bots, without an account, or until the match service has said. */
	TOptional<int32> GetRating() const { return Rating == NoRating ? TOptional<int32>() : Rating; }
	/** Server only. A rating other than the last one known is a change, by the match they've just played. */
	void SetRating(int32 NewRating);
	/** What their last match did to their rating, for the lobby to show. 0 until the match service has said, and if it did nothing. */
	int32 GetRatingChange() const { return RatingChange; }
	/** Server only: another match has ended, and what it did isn't known yet. */
	void ClearRatingChange();

	/** Server: the announcer tells them this about a kill. It's for whoever watches the replay through their eyes. */
	void RecordAnnouncement(EAnnouncement What);
	const FRecordedAnnouncement& GetRecordedAnnouncement() const { return RecordedAnnouncement; }

	int32 GetKills() const { return FMath::RoundToInt(GetScore()); }
	int32 GetDeaths() const { return Deaths; }
	int32 GetAssists() const { return Assists; }

	/** Server: back to no kills, deaths or assists. */
	void ResetScores();

	/**
	 * Server: a death for Victim, a kill for Killer unless that's nobody or the victim, and an assist for each of the other
	 * Attackers. Any of them may be null or have no player state. Hurting or killing a teammate earns nothing.
	 */
	static void CountKill(const AController* Victim, const AController* Killer, TConstArrayView<AController*> Attackers);

protected:
	/** To the player state they get on another map. Not whether they're ready, nor their score. */
	virtual void CopyProperties(APlayerState* Other) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UPlayerVoiceComponent> Voice;

	/** Not replicated: whose account it is isn't the other players' business. */
	FString AccountId;

	UPROPERTY(Replicated)
	int8 DuelSlot = INDEX_NONE;

	UPROPERTY(Replicated)
	int8 Team = INDEX_NONE;

	static constexpr int32 NoRating = MIN_int32;

	UPROPERTY(Replicated)
	int32 Rating = NoRating;

	UPROPERTY(Replicated)
	int32 RatingChange = 0;

	UPROPERTY(Replicated)
	bool bReady = false;

	UPROPERTY(Replicated)
	bool bHost = false;

	UPROPERTY(Replicated)
	bool bChangingMap = false;

	UPROPERTY(Replicated)
	int32 Deaths = 0;

	UPROPERTY(Replicated)
	int32 Assists = 0;

	UFUNCTION()
	void OnRep_RecordedAnnouncement();

	/** Only replays get this. */
	UPROPERTY(ReplicatedUsing = OnRep_RecordedAnnouncement)
	FRecordedAnnouncement RecordedAnnouncement;
};

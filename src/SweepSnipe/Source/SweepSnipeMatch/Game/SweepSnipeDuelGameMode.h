// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Game/DuelRules.h"
#include "Game/MatchRecord.h"
#include "Game/ReplayRecorder.h"
#include "Game/SweepSnipeGameMode.h"
#include "SweepSnipeDuelGameMode.generated.h"

/**
 * The game: two teams of one to four players each, humans or bots, not always as many on both sides. One against one is a
 * duel. The first team to the kills to win has won; killing a teammate costs a point. Everyone gathers in a lobby, without
 * pawns, where they pick their team and the host sets bots and the score, and the match starts once all are ready. After it,
 * or when a team has nobody left, it's back to the lobby. Someone who joins during a match plays at once, on the smaller team.
 * The teams start at their own ends (PlayerStarts tagged Slot0 and Slot1) for a short countdown. Kills don't stop play:
 * whoever died respawns where the base mode's weights say. A matchmade match is always a duel. The flow itself is
 * SweepSnipe::FDuelRules. Runs on the dedicated server; set as every map's game mode.
 */
UCLASS()
class SWEEPSNIPEMATCH_API ASweepSnipeDuelGameMode : public ASweepSnipeGameMode
{
	GENERATED_BODY()

public:
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void InitGameState() override;
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual void Logout(AController* Exiting) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnPlayerKilled(ASweepSnipeCharacter* Victim, AController* Killer) override;

	/** In the lobby: a player changes sides, if there's room. Bots make way. */
	void ChangeTeam(AController& Player, int32 Team);
	/** In the lobby, for the host. 0 for a number that goes by the size of the teams. */
	void SetHostKillsToWin(int32 Kills);

	/** A match that counts has ended. The match service is told too. */
	TMulticastDelegate<void(const SweepSnipe::FMatchRecord&)> OnMatchRecorded;

protected:
	/** Listens for the new pawn's shots. */
	virtual void FinishRestartPlayer(AController* NewPlayer, const FRotator& StartRotation) override;
	virtual void OnPlayerJoining(AController& Player) override;
	virtual void OnPlayerJoined(AController& Player) override;
	virtual int32 GetNumTeams() const override { return SweepSnipe::NumTeams; }
	virtual int32 GetMaxPlayers(int32 Humans) const override { return IsMatchmade() ? 1 : SweepSnipe::MaxTeamSize; }
	virtual FString GetTravelOptions() const override;
	virtual void OnBotsChanged() override;
	/** Their own end's. */
	virtual bool IsStartFor(const APlayerStart& Start, const AController& Player) const override;
	/** Nobody is in the level during the lobby, and the dead stay dead while the result shows. */
	virtual bool MaySpawn() const override;

private:
	static int32 SlotOf(const AController* Controller);
	static int32 TeamOf(const AController* Controller);
	static bool IsHuman(const AController* Controller);
	/** Those with a slot. */
	TArray<AController*> GetDuelists() const;
	int32 CountHumans(int32 Team) const;
	/** The team for someone who joins: the smaller one, counting bots that are still to come. */
	int32 PickTeam() const;
	/** The lowest nobody has, nor had earlier in this match. */
	int32 PickSlot() const;
	void CountTeams();
	/** In the lobby: the host's number, or one that goes by the size of the teams. */
	void UpdateKillsToWin();
	/** In the lobby: there's someone on each team and all have said they're ready. Bots always are. */
	bool IsEveryoneReady() const;
	void UnreadyEveryone();
	/** Times the last human to get ready, who keeps the others waiting, and removes them when it's up. */
	void WatchIdlePlayers();
	/** Sends home whoever is left alone in a matchmade match: nobody else can join it. */
	void WatchLonelyPlayer(float DeltaSeconds);
	/** Both teams at their own ends with full shield and ammo, for a new match. */
	void StartDuelists();
	/** The match is over or can't go on: everyone out of the level, with nothing scored and nobody ready. */
	void EnterLobby();
	/** Everyone's pawn, and every grenade in the air or on the ground. */
	void ClearLevel();
	void PublishState();

	/** Play begins: count what everyone does, unless one of them is a bot. */
	void BeginRecord();
	/** Ends the record, if there is one, before the scores are reset. LeftTeam is the team that has nobody left, which made the match end, or INDEX_NONE. */
	void EndRecord(int32 LeftTeam);
	void SendRecord(const SweepSnipe::FMatchRecord& Finished) const;
	/** Records the match that starts, if it's one that can count or a developer wants it. */
	void StartReplay();

	SweepSnipe::FDuelRules Rules;
	/** The match being played, until its result is final. */
	TOptional<SweepSnipe::FMatchRecord> Record;
	/** A match a team left, for as long as the other may turn out to have lost their connection too, and when that's over. */
	TOptional<SweepSnipe::FMatchRecord> LeftRecord;
	double LeftRecordTime = 0.0;
	FReplayRecorder Recorder;
	/** 0 for a number that goes by the size of the teams. */
	int32 HostKillsToWin = 0;
	/** How long someone has been alone in the lobby of a matchmade match. */
	float AloneSeconds = 0.f;
};

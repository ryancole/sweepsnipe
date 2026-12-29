// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Game/DuelRules.h"
#include "Game/MatchRecord.h"
#include "Game/ReplayRecorder.h"
#include "Game/SweepSnipeGameMode.h"
#include "SweepSnipeDuelGameMode.generated.h"

/**
 * The 1v1 duel: two players, humans or bots, first to DuelKillsToWin kills. They gather in a lobby, without pawns, and
 * the match starts once both are ready; after it, or when one leaves, it's back to the lobby. Both start at their own ends
 * (PlayerStarts tagged Slot0 and Slot1) for a short countdown. Kills don't stop play: whoever died respawns where the
 * base mode's weights say. The flow itself is SweepSnipe::FDuelRules. Runs on the dedicated server; set as the duel map's game mode.
 */
UCLASS()
class SWEEPSNIPEMATCH_API ASweepSnipeDuelGameMode : public ASweepSnipeGameMode
{
	GENERATED_BODY()

public:
	virtual void InitGameState() override;
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual void Logout(AController* Exiting) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnPlayerKilled(ASweepSnipeCharacter* Victim, AController* Killer) override;

	/** A match that counts has ended. The match service is told too. */
	TMulticastDelegate<void(const SweepSnipe::FMatchRecord&)> OnMatchRecorded;

protected:
	/** Listens for the new pawn's shots. */
	virtual void FinishRestartPlayer(AController* NewPlayer, const FRotator& StartRotation) override;
	virtual void OnPlayerJoining(AController& Player) override;
	virtual void OnPlayerJoined(AController& Player) override;
	virtual int32 GetMaxPlayers(int32 Humans) const override { return 2; }
	/** Their own end's. */
	virtual bool IsStartFor(const APlayerStart& Start, const AController& Player) const override;
	/** Nobody is in the level during the lobby, and the dead stay dead while the result shows. */
	virtual bool MaySpawn() const override;

private:
	static int32 SlotOf(const AController* Controller);
	/** Those with a slot. */
	TArray<AController*> GetDuelists() const;
	/** In the lobby: two players and each has said they're ready. Bots always are. */
	bool IsEveryoneReady() const;
	/** Times a human who keeps one who is ready waiting, and removes them when it's up. */
	void WatchIdlePlayers();
	/** Sends home whoever is left alone in a matchmade match: nobody else can join it. */
	void WatchLonelyPlayer(float DeltaSeconds);
	/** Both players at their own ends with full shield and ammo, for a new match. */
	void StartDuelists();
	/** The match is over or can't go on: everyone out of the level, with nothing scored and nobody ready. */
	void EnterLobby();
	/** Everyone's pawn, and every grenade in the air or on the ground. */
	void ClearLevel();
	void PublishState();

	/** Play begins: count what everyone does, unless one of them is a bot. */
	void BeginRecord();
	/** Ends the record, if there is one, before the scores are reset. Leaver is who made the match end, or null. */
	void EndRecord(const AController* Leaver);
	void SendRecord(const SweepSnipe::FMatchRecord& Finished) const;
	/** Records the match that starts, if it's one that can count or a developer wants it. */
	void StartReplay();

	SweepSnipe::FDuelRules Rules;
	/** The match being played, until its result is final. */
	TOptional<SweepSnipe::FMatchRecord> Record;
	/** A match someone left, for as long as the other may turn out to have lost their connection too, and when that's over. */
	TOptional<SweepSnipe::FMatchRecord> LeftRecord;
	double LeftRecordTime = 0.0;
	FReplayRecorder Recorder;
	/** How long someone has been alone in the lobby of a matchmade match. */
	float AloneSeconds = 0.f;
};

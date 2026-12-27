// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Game/DuelRules.h"
#include "Game/SweepSnipeGameMode.h"
#include "SweepSnipeDuelGameMode.generated.h"

/**
 * The 1v1 duel: two players, humans or bots, first to DuelKillsToWin kills. Each kill ends the round; both players respawn at their
 * own ends (PlayerStarts tagged Slot0 and Slot1) for a short countdown, then fight again. The flow itself is
 * SweepSnipe::FDuelRules. Runs on the dedicated server; set as the duel map's game mode.
 */
UCLASS()
class SWEEPSNIPE_API ASweepSnipeDuelGameMode : public ASweepSnipeGameMode
{
	GENERATED_BODY()

public:
	virtual void InitGameState() override;
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual void Logout(AController* Exiting) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	/** Never where they last started: logging in picks a start at random, before the player has a slot. */
	virtual bool ShouldSpawnAtStartSpot(AController* Player) override { return false; }
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnPlayerKilled(ASweepSnipeCharacter* Victim, AController* Killer) override;

protected:
	virtual void OnPlayerJoining(AController& Player) override;
	virtual void OnPlayerJoined(AController& Player) override;
	virtual int32 GetMaxPlayers(int32 Humans) const override { return 2; }

private:
	static int32 SlotOf(const AController* Controller);
	/** Those with a slot. */
	TArray<AController*> GetDuelists() const;
	/** Both players back to their spawns with full shield and ammo. */
	void RespawnDuelists();
	void PublishState();

	SweepSnipe::FDuelRules Rules;
	int32 LastScorerSlot = INDEX_NONE;
};

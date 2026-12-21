// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Game/DuelRules.h"
#include "Game/SweepSnipeGameMode.h"
#include "SweepSnipeDuelGameMode.generated.h"

/**
 * The 1v1 duel: two players, first to DuelKillsToWin kills. Each kill ends the round; both players respawn at their
 * own ends (PlayerStarts tagged Slot0 and Slot1) for a short countdown, then fight again. The flow itself is
 * SweepSnipe::FDuelRules. Runs on the dedicated server; set as the duel map's game mode.
 */
UCLASS()
class SWEEPSNIPE_API ASweepSnipeDuelGameMode : public ASweepSnipeGameMode
{
	GENERATED_BODY()

public:
	ASweepSnipeDuelGameMode();

	virtual void InitGameState() override;
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnPlayerKilled(ASweepSnipeCharacter* Victim, AController* Killer) override;

private:
	static int32 SlotOf(const AController* Controller);
	int32 CountDuelists() const;
	/** Both players back to their spawns with full shield and ammo. */
	void RespawnDuelists();
	void PublishState();

	SweepSnipe::FDuelRules Rules;
	int32 LastScorerSlot = INDEX_NONE;
};

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Game/DuelRules.h"
#include "Game/SweepSnipeGameMode.h"
#include "SweepSnipeDuelGameMode.generated.h"

/**
 * The 1v1 duel: two players, humans or bots, first to DuelKillsToWin kills. Both start at their own ends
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
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnPlayerKilled(ASweepSnipeCharacter* Victim, AController* Killer) override;

protected:
	virtual void OnPlayerJoining(AController& Player) override;
	virtual void OnPlayerJoined(AController& Player) override;
	virtual int32 GetMaxPlayers(int32 Humans) const override { return 2; }
	/** Their own end's. */
	virtual bool IsStartFor(const APlayerStart& Start, const AController& Player) const override;
	/** The dead stay dead while the result shows. */
	virtual bool MayRespawn() const override;

private:
	static int32 SlotOf(const AController* Controller);
	/** Those with a slot. */
	TArray<AController*> GetDuelists() const;
	/** Both players back to their own ends with full shield and ammo, for a new match. */
	void StartDuelists();
	void PublishState();

	SweepSnipe::FDuelRules Rules;
};

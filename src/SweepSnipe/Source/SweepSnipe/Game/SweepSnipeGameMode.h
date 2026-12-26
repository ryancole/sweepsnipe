// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Settings/SweepSnipeSettings.h"
#include "SweepSnipeGameMode.generated.h"

class ASweepSnipeBotController;
class ASweepSnipeCharacter;

/**
 * The basic rules: spawn, die, respawn. Counts kills, deaths and assists, but nobody wins. Runs on the dedicated server.
 *
 * Every mode builds on this, and gets bots from it. A bot is a player like any other: modes work with GetPlayers() and
 * OnPlayerJoining / OnPlayerJoined / Logout, which cover both, and say with GetMaxPlayers how many fit. A match asks for
 * bots with ?Bots=N?BotDifficulty=Easy|Normal|Hard in its URL, or later with ss.Bots. That many are kept in it, as far as
 * there's room: humans take their places, and they come back when humans leave.
 */
UCLASS()
class SWEEPSNIPE_API ASweepSnipeGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASweepSnipeGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void RestartPlayer(AController* NewPlayer) override;
	virtual void Tick(float DeltaSeconds) override;

	/** A player died. Counts it and respawns them after RespawnSeconds. */
	virtual void OnPlayerKilled(ASweepSnipeCharacter* Victim, AController* Killer);

	/** Everyone in the match, humans and bots. */
	TArray<AController*> GetPlayers() const;

	/** How many bots to keep in the match from now on, and how good. Ones of another difficulty are replaced. */
	void SetBots(int32 Count, EBotDifficulty Difficulty);
	EBotDifficulty GetBotDifficulty() const { return BotDifficulty; }

protected:
	/** For the score screen: the victim's death, the killer's kill and the assists of anyone else who had hurt them. */
	static void CountKill(const ASweepSnipeCharacter& Victim, const AController* Killer);
	/** Everyone back to no kills, deaths or assists. */
	void ResetScores();
	void RespawnAfterDelay(ASweepSnipeCharacter& Victim);

	/** A human or bot is about to spawn for the first time. */
	virtual void OnPlayerJoining(AController& Player) {}
	/** And has. */
	virtual void OnPlayerJoined(AController& Player) {}

	/** The most players the mode takes, given how many of them are human. */
	virtual int32 GetMaxPlayers(int32 Humans) const;

private:
	/** Bots leave at once to make room, but join one at a time and only once they can find their way around. */
	void UpdateBots(bool bMayAdd);
	void AddBot();
	void RemoveBot(ASweepSnipeBotController& Bot);
	/** Open ground away from everyone, for a bot in a level with too few player starts. */
	bool FindBotSpawn(FTransform& OutTransform) const;

	int32 WantedBots = 0;
	EBotDifficulty BotDifficulty = EBotDifficulty::Normal;
	int32 NextBotName = 0;
};

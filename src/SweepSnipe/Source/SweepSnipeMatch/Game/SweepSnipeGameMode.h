// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Game/MatchedPlayers.h"
#include "Game/SpawnWeights.h"
#include "GameFramework/GameModeBase.h"
#include "Settings/SweepSnipeMatchSettings.h"
#include "SweepSnipeGameMode.generated.h"

class APlayerStart;
class ASweepSnipeBotController;
class ASweepSnipeCharacter;
class ASweepSnipePlayerState;
struct FPlayableMap;

/**
 * The basic rules: spawn, die, respawn. Counts kills, deaths and assists, but nobody wins. Runs on the dedicated server.
 * This module isn't in the game players get.
 *
 * Every mode builds on this, and gets bots from it. A bot is a player like any other: modes work with GetPlayers() and
 * OnPlayerJoining / OnPlayerJoined / Logout, which cover both, and say with GetMaxPlayers how many fit. A match asks for
 * bots with ?Bots=N?BotDifficulty=Easy|Normal|Hard in its URL, or later with ss.Bots. That many are kept in it, as far as
 * there's room: humans take their places, and they come back when humans leave. In a mode with teams each has bots of its own.
 *
 * Players first appear at a starting point, a PlayerStart. After that they respawn at one of the PlayerStarts tagged
 * Respawn, chosen by weight: see SpawnWeights.h.
 */
UCLASS()
class SWEEPSNIPEMATCH_API ASweepSnipeGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASweepSnipeGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void InitGameState() override;
	/** Tells whoever started the server that it takes players now. */
	virtual void StartPlay() override;
	/** Refuses anyone without a valid pass for this match (PlayerPass.h), and anyone it wasn't made for (MatchedPlayers.h). */
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	/** Refuses anyone whose traffic isn't encrypted with the key of the account their pass is for (MatchEncryption.h). */
	virtual APlayerController* Login(UPlayer* NewPlayer, ENetRole InRemoteRole, const FString& Portal, const FString& Options, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	/** Notes whose account they play with. */
	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal = TEXT("")) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	/** A player who came along from another map has loaded this one. They get a new controller and player state, and don't log in. */
	virtual void HandleSeamlessTravelPlayer(AController*& Player) override;
	/** Does nothing while MaySpawn says no. */
	virtual void RestartPlayer(AController* NewPlayer) override;
	/** Null when every point has someone or something on it. */
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	/** Never where they last started. */
	virtual bool ShouldSpawnAtStartSpot(AController* Player) override { return false; }
	virtual void Tick(float DeltaSeconds) override;

	/** A player died. Counts it and respawns them after RespawnSeconds. */
	virtual void OnPlayerKilled(ASweepSnipeCharacter* Victim, AController* Killer);

	/** Everyone in the match, humans and bots. */
	TArray<AController*> GetPlayers() const;

	/** How many bots to keep in the match from now on, and how good. Ones of another difficulty are replaced. With teams, they're shared out, or it's told by team, as in "1v3". */
	void SetBots(const FString& Bots, EBotDifficulty Difficulty);
	/** The same for one team. */
	void SetTeamBots(int32 Team, int32 Count);
	void SetBotDifficulty(EBotDifficulty Difficulty);
	int32 GetWantedBots(int32 Team) const { return WantedBots.IsValidIndex(Team) ? WantedBots[Team] : 0; }
	EBotDifficulty GetBotDifficulty() const { return BotDifficulty; }

	/**
	 * Moves the server and everyone on it to another map, with the same bots and host. Players stay connected (seamless
	 * travel), and each is ASweepSnipePlayerState::IsChangingMap until they have loaded it. Does nothing while someone still is.
	 */
	void ChangeMap(const FPlayableMap& Map);

	/** The match service paired the players: there's no host, and results are rated. */
	bool IsMatchmade() const { return MatchedPlayers.IsMatchmade(); }

	/** The match service says how good whoever has this account is. */
	void SetRating(const FString& Account, int32 Rating);

protected:
	/** Listens for the new pawn's death. */
	virtual void FinishRestartPlayer(AController* NewPlayer, const FRotator& StartRotation) override;

	/** For the score screen: the victim's death, the killer's kill and the assists of anyone else who had hurt them. */
	static void CountKill(const ASweepSnipeCharacter& Victim, const AController* Killer);
	/** Counts kills in a row, and has the announcer tell the killer, and nobody else, what was special about this one. Not a kill that won the match: the result has music of its own. */
	TOptional<EAnnouncement> AnnounceKill(const ASweepSnipeCharacter& Victim, AController* Killer, bool bWonMatch = false);
	/** Everyone back to no kills, deaths or assists. */
	void ResetScores();
	void RespawnAfterDelay(ASweepSnipeCharacter& Victim);
	/** Every death must be recorded, to respawn people away from it. */
	void RecordDeath(const ASweepSnipeCharacter& Victim);
	/** A new match: the next spawns are at starting points, and nothing that happened before matters to them. */
	void StartOver();

	/** They're in the match already: they appear at a respawn point, not at a starting point. */
	void SkipStartingPoint(const AController& Player) { Entered.Add(&Player); }

	/** Whether a player may use this starting point when they first appear. */
	virtual bool IsStartFor(const APlayerStart& Start, const AController& Player) const { return true; }
	/** Whether anyone may appear in the level now, first or again. A mode that says no brings them in itself later. */
	virtual bool MaySpawn() const { return true; }

	/** A human or bot is about to come in, before they first spawn. */
	virtual void OnPlayerJoining(AController& Player) {}
	/** And has. They have a pawn if MaySpawn allows. */
	virtual void OnPlayerJoined(AController& Player) {}

	/** Shows everyone a line of text. Joining and leaving are announced already. */
	void Announce(const FText& Message);

	/** 0 for a mode without teams. */
	virtual int32 GetNumTeams() const { return 0; }
	/** The most players the mode takes, or each team if it has them, given how many of them are human. */
	virtual int32 GetMaxPlayers(int32 Humans) const;
	/** What to add to the URL of the next map, to go on there as here. */
	virtual FString GetTravelOptions() const;
	/** How many bots there should be, or how good, has changed. */
	virtual void OnBotsChanged() {}

private:
	/** Ends the process once no human has been here for long enough, if the command line asks for that. */
	void ExitWhenEmpty(float DeltaSeconds);

	/** Asks the match service for everyone's rating, to show their rank. */
	void AskRatings();

	/** Makes the newcomer the host if there's none, or if they were before the map changed. A matchmade match has none. */
	void WelcomeHost(ASweepSnipePlayerState& Newcomer);

	/** Bots leave at once to make room, but join one at a time and only once they can find their way around. */
	void UpdateBots(bool bMayAdd);
	void AddBot(int32 Team);
	void RemoveBot(ASweepSnipeBotController& Bot);
	/** Open ground away from everyone, for a bot in a level with too few player starts. */
	bool FindBotSpawn(FTransform& OutTransform) const;

	/** Note where everyone alive is. */
	void RecordPresence();
	/** Nobody stands there and nothing solid is in it. */
	bool IsSpotFree(const FVector& Location, const AActor* Ignored = nullptr) const;
	bool IsStartFree(const APlayerStart& Start) const;
	/** Ground beside a starting point, for a player whose teammates have taken all of theirs: maps have one for each team. */
	bool FindSpotBesideStart(const AController& Player, FTransform& OutTransform) const;
	/** The free one with the most weight for the player, or null. */
	APlayerStart* PickStart(const AController& Player, TConstArrayView<APlayerStart*> Starts);

	SweepSnipe::FMatchedPlayers MatchedPlayers;

	SweepSnipe::FSpawnHistory SpawnHistory;
	FRandomStream SpawnRandom;
	double NextPresenceTime = 0.0;
	/** Who has spawned since the match began. */
	TSet<TWeakObjectPtr<const AController>> Entered;

	/** Kills since each player last died, for AnnounceKill. */
	TMap<TWeakObjectPtr<const AController>, int32> Streaks;

	/** From -EmptyExitSeconds; 0 to stay up. */
	float EmptyExitSeconds = 0.f;
	float EmptySeconds = 0.f;
	/** What the match service was last told. */
	TOptional<bool> SaidEmpty;

	/** By team, or one number without teams. */
	TArray<int32> WantedBots;
	EBotDifficulty BotDifficulty = EBotDifficulty::Normal;
	int32 NextBotName = 0;
};

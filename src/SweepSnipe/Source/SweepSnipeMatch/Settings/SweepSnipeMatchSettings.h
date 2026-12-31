// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Game/BotDifficulty.h"
#include "Settings/SweepSnipeSettings.h"
#include "SweepSnipeMatchSettings.generated.h"

/** What makes one bot better than another. Angles are as seen unscoped; zooming in makes them that many times smaller. */
USTRUCT(BlueprintType)
struct FBotSkill
{
	GENERATED_BODY()

	/** To notice someone who comes into view nearby. Longer the further away they are. */
	UPROPERTY(EditAnywhere, Category = "Bot", meta = (ClampMin = "0", Units = "s"))
	float ReactionSeconds = 0.35f;

	/** Spent lining up each shot, give or take. */
	UPROPERTY(EditAnywhere, Category = "Bot", meta = (ClampMin = "0", Units = "s"))
	float AimSeconds = 0.5f;

	/** How far off its aim usually is. */
	UPROPERTY(EditAnywhere, Category = "Bot", meta = (ClampMin = "0", Units = "deg"))
	float AimErrorDegrees = 1.2f;

	/** How far it drags the reticle in the one simulation tick a shot sweeps over. */
	UPROPERTY(EditAnywhere, Category = "Bot", meta = (ClampMin = "0", Units = "deg"))
	float SweepDegrees = 3.f;

	/** How far off it is in pressing the trigger as the reticle crosses the target. */
	UPROPERTY(EditAnywhere, Category = "Bot", meta = (ClampMin = "0", Units = "s"))
	float TimingErrorSeconds = 0.012f;

	/** Its view turns no faster than this. */
	UPROPERTY(EditAnywhere, Category = "Bot", meta = (ClampMin = "1", Units = "deg/s"))
	float TurnDegreesPerSecond = 400.f;

	/** It aims by where a target was this long ago and how it was moving, so changing direction throws it off. */
	UPROPERTY(EditAnywhere, Category = "Bot", meta = (ClampMin = "0", Units = "s"))
	float TrackingLagSeconds = 0.13f;

	/** Of throwing a grenade when it thinks of it and someone is in range. */
	UPROPERTY(EditAnywhere, Category = "Bot", meta = (ClampMin = "0", ClampMax = "1"))
	float GrenadeChance = 0.4f;

	/** To think of a melee once someone is close enough for one. */
	UPROPERTY(EditAnywhere, Category = "Bot", meta = (ClampMin = "0", Units = "s"))
	float MeleeReactionSeconds = 0.35f;
};

/**
 * Tuning for what only the server decides: respawn points, match rules and bots. What clients need to know too is in
 * USweepSnipeSettings. Lives in Config/DefaultGame.ini under [/Script/SweepSnipeMatch.SweepSnipeMatchSettings].
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Sweep Snipe Match"))
class SWEEPSNIPEMATCH_API USweepSnipeMatchSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	USweepSnipeMatchSettings();

	static const USweepSnipeMatchSettings& Get() { return *GetDefault<USweepSnipeMatchSettings>(); }

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	// ---- Spawning ----
	// Which respawn point a player gets: the one with the most weight. Halo 3's figures as measured by players; see
	// etc/design/spawning.md.

	/** The distances below are in tiles of the grid they were measured on. How big one is, is an estimate. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning", meta = (ClampMin = "0.01"))
	float SpawnTileWU = 2.f;

	/** Every respawn point's weight before anything else. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning")
	float SpawnBaseWeight = 1000.f;

	/** Added for each opponent near the point lately. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning")
	float SpawnEnemyWeight = -500.f;

	/** Added for each teammate near the point lately. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning")
	float SpawnAllyWeight = 500.f;

	/** Added for each recent death near the point, the player's own or a teammate's. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning")
	float SpawnDeathWeight = -700.f;

	/** How much of a death's weight is gone per second. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning", meta = (ClampMin = "0"))
	float SpawnDeathRecoveryPerSecond = 100.f;

	/** How long having been near a point counts. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning", meta = (ClampMin = "0", Units = "s"))
	float SpawnMemorySeconds = 7.f;

	/** Within this many tiles a player's weight counts in full... */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning", meta = (ClampMin = "0"))
	float SpawnPlayerFullTiles = 1.f;

	/** ...and it falls evenly to nothing at this many. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning", meta = (ClampMin = "0"))
	float SpawnPlayerZeroTiles = 6.f;

	/** The same for a death. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning", meta = (ClampMin = "0"))
	float SpawnDeathFullTiles = 2.5f;

	UPROPERTY(Config, EditAnywhere, Category = "Spawning", meta = (ClampMin = "0"))
	float SpawnDeathZeroTiles = 6.f;

	// ---- Duel ----
	// Initial values, to tune by play; the design doc doesn't set match rules yet.

	/** Kills to win a duel. A match of larger teams takes this many for each player of the larger one, unless the host picks another number. */
	UPROPERTY(Config, EditAnywhere, Category = "Duel", meta = (ClampMin = "1"))
	int32 DuelKillsToWin = 5;

	/** Before a match both teams are at their own ends and can move, but not fire. */
	UPROPERTY(Config, EditAnywhere, Category = "Duel", meta = (ClampMin = "0", Units = "s"))
	float DuelCountdownSeconds = 3.f;

	/** How long the result shows before everyone goes back to the lobby. */
	UPROPERTY(Config, EditAnywhere, Category = "Duel", meta = (ClampMin = "0", Units = "s"))
	float DuelMatchOverSeconds = 8.f;

	/** In the lobby, how long the last player to get ready can keep the others waiting before they're removed. 0 for ever. */
	UPROPERTY(Config, EditAnywhere, Category = "Duel", meta = (ClampMin = "0", Units = "s"))
	float DuelReadySeconds = 60.f;

	/** How long someone can be alone in the lobby of a matchmade match, which nobody else can join, before they're sent back to the menu. Long enough for the other to load the map. 0 for ever. */
	UPROPERTY(Config, EditAnywhere, Category = "Duel", meta = (ClampMin = "0", Units = "s"))
	float MatchmadeAloneSeconds = 90.f;

	// ---- Announcer ----
	// Initial values, to tune by play.

	/** A rifle kill from at least this far is a long shot. The maps are 112 m (Drydock), 116 m (Ropeway), 124 m (Spillway) and 174 m (Farfield) from end to end. */
	UPROPERTY(Config, EditAnywhere, Category = "Announcer", meta = (ClampMin = "0", Units = "m"))
	float LongShotMetres = 80.f;

	/** The announcer speaks up each time a player has killed this many more without dying. */
	UPROPERTY(Config, EditAnywhere, Category = "Announcer", meta = (ClampMin = "2"))
	int32 StreakKills = 3;

	// ---- Bots ----
	// Initial values, to tune by play.

	/** The most bots a mode without a player limit takes. */
	UPROPERTY(Config, EditAnywhere, Category = "Bots", meta = (ClampMin = "0", ClampMax = "32"))
	int32 MaxBots = 8;

	UPROPERTY(Config, EditAnywhere, Category = "Bots")
	FBotSkill EasyBot;

	UPROPERTY(Config, EditAnywhere, Category = "Bots")
	FBotSkill NormalBot;

	UPROPERTY(Config, EditAnywhere, Category = "Bots")
	FBotSkill HardBot;

	/** What bots are called, in turn. */
	UPROPERTY(Config, EditAnywhere, Category = "Bots")
	TArray<FString> BotNames;

	/** Where a level has fewer player starts than players, bots start on open ground at least this far from anyone. */
	UPROPERTY(Config, EditAnywhere, Category = "Bots", meta = (ClampMin = "0", Units = "m"))
	float BotSpawnMinMetres = 40.f;

	/** And at most this far from a player start. */
	UPROPERTY(Config, EditAnywhere, Category = "Bots", meta = (ClampMin = "0", Units = "m"))
	float BotSpawnMaxMetres = 120.f;

	const FBotSkill& GetBotSkill(EBotDifficulty Difficulty) const
	{
		return Difficulty == EBotDifficulty::Easy ? EasyBot : Difficulty == EBotDifficulty::Hard ? HardBot : NormalBot;
	}
};

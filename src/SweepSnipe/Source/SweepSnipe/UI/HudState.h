// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/HudMath.h"

class APlayerController;
class ASweepSnipeCharacter;
class ASweepSnipePlayerState;
class ASweepSnipeReplayController;

/** Everything the HUD shows, read from the game once a frame. The HUD's widgets only ever look at this. */
struct SWEEPSNIPE_API FHudState
{
	void Update(const APlayerController& PC);

	/** World time, for flashing and fading. */
	double Time = 0.0;

	/** Controlling a living character. The fields down to Messages only mean anything then. */
	bool bAlive = false;

	float ShieldFraction = 0.f;
	bool bShieldFlashing = false;

	int32 MagazineAmmo = 0;
	int32 MagazineSize = 0;
	int32 ReserveAmmo = 0;
	bool bReloading = false;
	/** The rocket launcher is in the hands, rather than the rifle: the ammo above is its. */
	bool bLauncherHeld = false;
	/** And one is carried at all. */
	bool bLauncherCarried = false;
	int32 GrenadeCount = 0;

	bool bScoped = false;
	float Magnification = 1.f;
	/** Half the angle of the cone unscoped shots leave in. */
	float SpreadDegrees = 0.f;
	float FieldOfView = 90.f;
	/** The aim is on a living opponent, in plain sight and within hitscan range. */
	bool bOnTarget = false;
	/** The same for a teammate, who can be hurt too. */
	bool bOnTeammate = false;
	/** From the eye to whatever the aim is on (cm), or negative when that's beyond the rifle's range. Only while scoped. */
	float AimDistance = -1.f;
	/** Degrees above level. */
	float AimPitch = 0.f;

	/** Looking through the scope, which has its own readouts and takes the place of some of the HUD. */
	bool IsInScope() const { return bAlive && bScoped; }

	// ---- Hits the server confirmed ----
	double HitTime = -1000.0;
	bool bHitKilled = false;
	bool bHitHeadshot = false;
	/** What to call the melee kill just made; empty the rest of the time. */
	FText MeleeKill;

	// ---- Messages: the middle of the screen, alive or not ----
	FText Message;
	FText Detail;
	FLinearColor MessageColor = FLinearColor::White;
	/** From the server, such as who joined: oldest first, each until it has faded out. */
	struct FNotice
	{
		FText Text;
		float Opacity = 1.f;
	};
	TArray<FNotice> Notices;

	/** Who is talking within earshot, you included, by name. */
	static constexpr int32 MaxVoices = 4;
	TArray<FText> Voices;

	bool bDead = false;
	/** When they died, while bDead. */
	double DeathTime = 0.0;

	// ---- Duel ----
	bool bDuel = false;
	/** SLobby is up, which takes the HUD's place. */
	bool bInLobby = false;
	FText Clock;
	FText Mode;
	int32 KillsToWin = 1;

	/** One team's row on the score board. */
	struct FScore
	{
		int32 Team = 0;
		int32 Kills = 0;
		bool bMine = false;
		bool bPresent = false;
	};
	/** Yours first, whoever leads, as on the score screen. */
	FScore Scores[2];

	/** A living teammate, whom the HUD marks wherever they are, also behind walls. */
	struct FTeammate
	{
		FText Name;
		/** Just above their head, as a fraction of the screen. */
		FVector2D Place = FVector2D::ZeroVector;
	};
	/** Those on screen. */
	TArray<FTeammate> Teammates;

	// ---- Score screen ----
	bool bScoresShown = false;
	/** Everyone in the match, your team first. Only kept up to date while shown. */
	TArray<SweepSnipe::FScoreLine> ScoreLines;

	/** The HUD is hidden in a replay. */
	bool bHidden = false;

private:
	/** Whose HUD it is: the local player's, or in a replay that of whoever the viewer looks through or is with. */
	struct FSubject
	{
		explicit FSubject(const APlayerController& PC);

		const ASweepSnipeReplayController* Replay = nullptr;
		/** Null unless we see through their eyes. */
		const ASweepSnipeCharacter* Character = nullptr;
		const ASweepSnipePlayerState* Player = nullptr;
		FRotator Aim = FRotator::ZeroRotator;
	};

	void UpdateCharacter(const FSubject& Subject, const ASweepSnipeCharacter& Character);
	/** The hits of a player in a replay, whose own machine was told of them. */
	void UpdateReplayHit(const FSubject& Subject);
	void UpdateNotices(const APlayerController& PC);
	void UpdateVoices(const APlayerController& PC);
	void UpdateDuel(const APlayerController& PC, const FSubject& Subject);
	void UpdateTeammates(const APlayerController& PC, const FSubject& Subject);
	void UpdateScoreLines(const APlayerController& PC);

	TWeakObjectPtr<const ASweepSnipeCharacter> LastCharacter;
	SweepSnipe::FShieldFlash ShieldFlash;
};

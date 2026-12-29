// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Replay/MatchReplay.h"
#include "SweepSnipeReplayController.generated.h"

class ASweepSnipeCharacter;
class ASweepSnipePlayerState;
class SReplayViewer;
class SSweepSnipeHud;
class UDemoNetDriver;
struct FEnumerateEventsResult;

/** Where whoever watches a replay looks from. */
enum class EReplayCamera : uint8
{
	/** Anywhere: they fly it. */
	Free,
	/** Over a player's shoulder. */
	Behind,
	/** As the player saw it, with their gun, scope and HUD. */
	Eyes,
};

/**
 * Whoever watches a replay (etc/design/replays.md): its cameras, its time and its keys. SReplayViewer shows them on screen.
 * Start the game with -Replay=<name> to watch one in Saved/Demos.
 *
 * The engine makes it on the server, when recording begins, and it reaches the game in the recording (the game mode's
 * ReplaySpectatorPlayerControllerClass). Meanwhile it's in the match, but isn't a player.
 */
UCLASS()
class SWEEPSNIPE_API ASweepSnipeReplayController : public APlayerController
{
	GENERATED_BODY()

public:
	ASweepSnipeReplayController();

	/** Plays a replay in Saved/Demos. False if it can't. */
	static bool Play(UGameInstance& Game, const FString& Name);
	/** Who watches the replay playing in this world. Null if there's none, as in a match. */
	static ASweepSnipeReplayController* Get(const UWorld& World);

	/** The replay has someone hitting someone else. */
	static void NoteHit(const UWorld& World, const APawn* Shooter, bool bKilled, bool bHeadshot);
	/** The replay has a rifle shot. */
	static void NoteShot(const UWorld& World, const APawn* Shooter, const FRecordedShot& Shot);

	/** None, or everyone in the match would see another player. */
	virtual void InitPlayerState() override {}
	virtual void PlayerTick(float DeltaTime) override;

	// ---- Camera ----
	EReplayCamera GetCamera() const { return Camera; }
	void SetCamera(EReplayCamera NewCamera);
	/** The slot of the player the camera is with. While flying, whoever it was last with. */
	int32 GetFollowed() const { return FollowedSlot; }
	/** Go with this player, through their eyes unless the camera was behind someone. */
	void Follow(int32 Slot);
	/** Null between their pawns too. */
	ASweepSnipeCharacter* GetFollowedCharacter() const;
	/** The player whose eyes we're looking through. Null if we aren't. */
	const ASweepSnipeCharacter* GetWatched() const;
	const ASweepSnipePlayerState* GetPlayer(int32 Slot) const;
	/** The player the camera is with is blue, as in their own game, and the other one red. */
	FLinearColor GetColor(int32 Slot) const;

	// ---- Time ----
	/** Seconds into the replay. While it's on its way somewhere else, that. */
	float GetTime() const;
	float GetTotalTime() const;
	void GoTo(float Time);
	void Skip(float Seconds) { GoTo(GetTime() + Seconds); }
	bool IsPaused() const { return bWantPause; }
	void TogglePause();
	float GetSpeed() const { return Speed; }
	void ChangeSpeed(int32 Steps);
	/** To a moment before the next kill, or the last. */
	void GoToKill(bool bNext);

	/** In order. Empty until they've been read from the replay. */
	const TArray<SweepSnipe::Replay::FKill>& GetKills() const { return Kills; }
	/** The one that has just happened, for a few seconds. */
	const SweepSnipe::Replay::FKill* GetRecentKill() const;

	// ---- Shown ----
	bool AreSweepsShown() const { return bSweeps; }
	void ToggleSweeps();
	/** What the last shot swept and hit, while it's drawn. */
	FText GetShotText() const;
	/** The HUD, the timeline and all. */
	bool IsUIShown() const { return bUI; }
	void Leave();

	/** The followed player's last hit, for their HUD. */
	struct FHit
	{
		/** World time. */
		double Time = -1000.0;
		bool bKilled = false;
		bool bHeadshot = false;
	};
	const FHit& GetLastHit() const { return LastHit; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void SetupInputComponent() override;

private:
	UDemoNetDriver* GetReplay() const;
	void UpdateViewTarget();
	void UpdatePause();
	void ReadKills(const FEnumerateEventsResult& Result);
	/** After a jump in time: what machines make for themselves, such as corpses, is from another moment. */
	void ClearEffects() const;
	void ChangeFlySpeed(float Factor);

	EReplayCamera Camera = EReplayCamera::Free;
	int32 FollowedSlot = 0;

	bool bWantPause = false;
	float Speed = 1.f;
	/** Where it's going, until it's there. */
	TOptional<float> Target;
	/** And where to go after that. */
	TOptional<float> NextTarget;

	TArray<SweepSnipe::Replay::FKill> Kills;
	bool bAskedForKills = false;

	bool bSweeps = false;
	FText ShotText;
	double ShotTextTime = -1000.0;
	bool bUI = true;
	FHit LastHit;

	TSharedPtr<SReplayViewer> Viewer;
	TSharedPtr<SSweepSnipeHud> Hud;
};

/** Looks from behind the player the viewer follows, and stays put while they have no pawn. The rest is the engine's: flying, and seeing through a pawn's own camera. */
UCLASS()
class SWEEPSNIPE_API ASweepSnipeReplayCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

protected:
	virtual void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;

private:
	/** What was last seen with a player, and with whom. */
	FMinimalViewInfo LastView;
	EReplayCamera LastCamera = EReplayCamera::Free;
	int32 LastSlot = INDEX_NONE;
};

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "Effects/Announcer.h"
#include "GameFramework/PlayerController.h"
#include "Replay/MatchReplay.h"
#include "SweepSnipeReplayController.generated.h"

class ASweepSnipeCharacter;
class ASweepSnipePlayerState;
class FReplayBenchmark;
class FVideoExport;
class SReplayViewer;
class SSweepSnipeHud;
class UDemoNetDriver;
struct FEnumerateEventsResult;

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

	/** The announcer told this player something: heard through their eyes, dead or alive. Does nothing in a match. */
	static void NoteAnnouncement(const UWorld& World, const ASweepSnipePlayerState* To, EAnnouncement What);
	/** The announcer says something that's for everyone. */
	void AnnounceNow(EAnnouncement What);
	/** On its way to another moment: nothing that arrives now has just happened. */
	static bool IsJumping(const UWorld& World);
	/** Whether what was recorded at this time has just happened, rather than come with a jump or from the match before. */
	static bool IsNow(const UWorld& World, float Time);
	/** On its way to another moment: how long before it something recorded at this time began. 0 otherwise, or if the time isn't known. */
	static float GetSecondsBefore(const UWorld& World, float Time);

	/** None, or everyone in the match would see another player. */
	virtual void InitPlayerState() override {}
	virtual void PlayerTick(float DeltaTime) override;

	// ---- Camera ----
	EReplayCamera GetCamera() const { return Camera; }
	void SetCamera(EReplayCamera NewCamera);
	/** Where a clip's own camera is now. False unless one is playing that has it. */
	bool GetPathView(FVector& OutLocation, FRotator& OutRotation) const;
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
	/** Everyone's slots now, team by team: the keys from 1 follow them in this order. */
	TArray<int32> GetSlots() const;
	/** The one of these, or INDEX_NONE. */
	int32 GetSlotAt(int32 Index) const;
	/** What to call them on screen: in a video, their opponent has no name unless the player wants it. */
	FText GetPlayerText(int32 Slot) const;

	// ---- Time ----
	/** Seconds into the replay. While it's on its way somewhere else, that. */
	float GetTime() const;
	float GetTotalTime() const;
	/** Ends the clip that's playing. */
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

	// ---- Clips ----
	/** The one being made or watched. Empty until there's one. */
	const SweepSnipe::Replay::FClip& GetClip() const { return Clip; }
	void MarkStart();
	void MarkEnd();
	/** Puts the free camera on the clip's path here, at this moment. */
	void AddPoint();
	/** Takes away the point nearest to this moment. */
	void RemovePoint();
	void PlayClip();
	/** The next of the best moments: the player's own, or if we don't know who they are, of whoever the camera is with. */
	void SuggestClip();
	/** Only of the player's past matches. */
	void SaveClip();
	/** Plays the clip and makes a video of it. */
	void ExportClip();
	bool IsExporting() const { return Export.IsValid() || bExportWaiting; }
	bool AreNamesHidden() const { return bHideNames; }
	void ToggleNames() { bHideNames = !bHideNames; }
	/** News of the above, for a few seconds. */
	FText GetNotice() const;

	// ---- Shown ----
	bool AreSweepsShown() const { return bSweeps; }
	void ToggleSweeps();
	/** What the last shot swept and hit, while it's drawn. */
	FText GetShotText() const;
	/** The HUD, the timeline and all. */
	bool IsUIShown() const { return bUI; }
	/** The timeline and buttons, which a video never has. */
	bool IsBarShown() const { return bUI && !Export.IsValid(); }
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
	/** Before and after a jump in time. */
	void StopSounds();
	/** After a jump in time: what machines make for themselves, such as corpses, is from another moment. */
	void ClearEffects() const;
	void ChangeFlySpeed(float Factor);
	void Jump(float Time);
	/** Gives the clip the camera in use. False, telling the player, if there's no clip or it can't. */
	bool TakeCamera();
	void BeginClip(float LeadSeconds);
	/** Leaves the camera where the clip had it. */
	void EndClip();
	void UpdateClip();
	void CancelExport();
	void Tell(const FText& News);

	EReplayCamera Camera = EReplayCamera::Free;
	int32 FollowedSlot = 0;

	bool bWantPause = false;
	/** After a jump, frames the world still has to run before it may pause: until then nothing in it has been posed or placed. */
	int32 FramesToSettle = 0;
	float Speed = 1.f;
	/** Where it's going, until it's there. */
	TOptional<float> Target;
	/** And where to go after that. */
	TOptional<float> NextTarget;

	TArray<SweepSnipe::Replay::FKill> Kills;
	bool bAskedForKills = false;

	SweepSnipe::Replay::FClip Clip;
	bool bPlayingClip = false;
	TArray<SweepSnipe::Replay::FClip> Suggested;
	int32 NextSuggested = 0;
	int32 SuggestedSlot = INDEX_NONE;
	/** The clip is on its way to its start, to be recorded from there. */
	bool bExportWaiting = false;
	TSharedPtr<FVideoExport> Export;
	/** Being written still. */
	TSharedPtr<FVideoExport> Writing;
	bool bHideNames = true;
	FText Notice;
	double NoticeTime = -1000.0;
	bool bSetUp = false;
	/** Null but for developers measuring the game. */
	TSharedPtr<FReplayBenchmark> Benchmark;

	bool bSweeps = false;
	FText ShotText;
	double ShotTextTime = -1000.0;
	bool bUI = true;
	FHit LastHit;
	FAnnouncer Announcer;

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

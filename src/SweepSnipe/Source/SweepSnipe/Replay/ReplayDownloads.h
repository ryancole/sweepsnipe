// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Interfaces/IHttpRequest.h"
#include "Online/StatsService.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ReplayDownloads.generated.h"

/** Gets the replays of this player's past matches and plays them. The match service gives the link to each. */
UCLASS()
class SWEEPSNIPE_API UReplayDownloads : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** An empty Error means that it's about to play. */
	using FOnOpened = TFunction<void(const FText& Error)>;

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override { return !IsRunningDedicatedServer(); }
	virtual void Deinitialize() override;

	/** Downloads a match's replay, unless it's here already, and plays it, with this player in OwnSlot, or a clip of it. Never answers before it returns. Forgets the one under way, if any. */
	void Open(const FGuid& Match, int32 OwnSlot, FOnOpened OnDone);
	void Open(const SweepSnipe::Replay::FClip& Clip, FOnOpened OnDone);
	/** Its OnDone won't be called. */
	void Cancel();
	bool IsBusy() const { return bool(OnDone); }

	/** The player leaves the replay for the menu. */
	void NoteLeaving() { bReturning = bWatching; }
	/** Whether they've just come back from one of these, so that the menu can go on where they were. Only true once. */
	bool TakeReturning();
	/** Whether what was opened last is a clip. */
	bool IsClip() const { return Clip.IsSet(); }

	/** The match being watched. Null if it isn't one of the player's past matches. */
	const FGuid* GetMatch() const { return bWatching ? &Wanted : nullptr; }
	/** This player in it, if known. */
	int32 GetOwnSlot() const { return bWatching ? OwnSlot : INDEX_NONE; }
	/** What to play of it. Null for all. */
	const SweepSnipe::Replay::FClip* GetClip() const { return bWatching ? Clip.GetPtrOrNull() : nullptr; }
	/** Keeps a clip of it. OnSaved gets an error, or nothing. */
	void SaveClip(const SweepSnipe::Replay::FClip& NewClip, FOnOpened OnSaved);

	/** Saves a replay whole or not at all. */
	static bool Save(const FString& File, TConstArrayView<uint8> Bytes);
	/** Where one is kept, and its name for the engine. */
	static FString GetFile(const FGuid& Match);
	static FString GetName(const FGuid& Match);

private:
	void Begin(FOnOpened InOnDone);
	void Download(const FString& Link);
	void Play();
	/** Whether the engine could play it: it says so to nobody we can ask. */
	void WatchStart();
	void Finish(const FText& Error);
	void DeleteOld() const;

	FStatsService Service;
	TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Request;
	FTSTicker::FDelegateHandle PlayHandle;
	FOnOpened OnDone;
	FGuid Wanted;
	int32 OwnSlot = INDEX_NONE;
	TOptional<SweepSnipe::Replay::FClip> Clip;
	FStatsService ClipService;
	bool bWatching = false;
	bool bReturning = false;
};

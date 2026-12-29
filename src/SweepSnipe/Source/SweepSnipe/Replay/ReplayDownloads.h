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

	/** Downloads a match's replay, unless it's here already, and plays it. Never answers before it returns. Forgets the one under way, if any. */
	void Open(const FGuid& Match, FOnOpened OnDone);
	/** Its OnDone won't be called. */
	void Cancel();
	bool IsBusy() const { return bool(OnDone); }

	/** The player leaves the replay for the menu. */
	void NoteLeaving() { bReturning = bWatching; }
	/** Whether they've just come back from one of these, so that the menu can go on where they were. Only true once. */
	bool TakeReturning();

	/** Saves a replay whole or not at all. */
	static bool Save(const FString& File, TConstArrayView<uint8> Bytes);
	/** Where one is kept, and its name for the engine. */
	static FString GetFile(const FGuid& Match);
	static FString GetName(const FGuid& Match);

private:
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
	bool bWatching = false;
	bool bReturning = false;
};

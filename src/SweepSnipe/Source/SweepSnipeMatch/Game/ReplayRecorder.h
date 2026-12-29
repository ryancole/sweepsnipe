// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UWorld;

namespace SweepSnipe::Replay
{
	struct FKill;
}

/**
 * Records a match on the dedicated server with the engine's replay system, into Saved/Demos. See etc/design/replays.md.
 * With -RecordReplays it records every match, for developers. -MeasureTicks prints what the server's frames cost, recording or not.
 */
class FReplayRecorder
{
public:
	~FReplayRecorder();

	/** The match begins, with its players in the level. It's recorded if Name says as what, or for a developer. */
	void Start(UWorld& World, const FString& Name);
	/**
	 * It's over. Before the players leave the level. Does nothing if none was begun. Nothing more is recorded, but Tick ends the replay:
	 * the engine crashes if that's while someone's connection is being closed, as when they left.
	 */
	void Stop(UWorld& World);
	void Tick(UWorld& World);
	/** Stops, and ends the replay now: the level is going. */
	void Finish(UWorld& World);
	/** Of the replay being recorded. Empty if there's none. */
	const FString& GetName() const { return RecordingName; }
	/** Marks one that counts, now. */
	void AddKill(UWorld& World, const SweepSnipe::Replay::FKill& Kill);

private:
	void MeasureFrame();
	void PrintFrames() const;

	bool bStarted = false;
	FString RecordingName;
	FDelegateHandle FrameHandle;
	/** What each frame took, in ms, without the wait for the next one. */
	TArray<float> Frames;
};

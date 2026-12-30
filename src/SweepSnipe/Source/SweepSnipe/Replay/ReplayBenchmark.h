// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class ASweepSnipeReplayController;

/**
 * Measures the game by playing a replay through a player's eyes, so that every run draws the same (scripts/benchmark.ps1).
 *
 *  -Replay=<name> -ReplayBenchmark=<file>	Writes the frames' times to <file> (.csv), over 25 s of the match.
 *  -ReplayShots=<folder>	Instead, pauses at a few moments, and at each saves a picture and logs what the GPU spent its time on.
 *
 * The game closes when it's done. Not in Shipping builds, which have no profiler.
 */
class FReplayBenchmark
{
public:
	/** Null unless the command line asks for one. */
	static TSharedPtr<FReplayBenchmark> Create();

	/** Every frame, once the replay plays. */
	void Tick(ASweepSnipeReplayController& Viewer);

private:
	void TickFrames(ASweepSnipeReplayController& Viewer);
	void TickShots(ASweepSnipeReplayController& Viewer);

	/** Either of them is set. */
	FString CsvFile;
	FString ShotFolder;

	bool bStarted = false;
	TSharedFuture<FString> Written;
	bool bCapturing = false;

	int32 Shot = INDEX_NONE;
	int32 Step = 0;
	/** When this step of the shot began. */
	double StepTime = 0.0;
};

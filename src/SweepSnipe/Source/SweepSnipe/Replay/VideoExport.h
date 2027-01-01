// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Replay/VideoWriter.h"

class UWorld;

/** Records what the player sees and hears into a video file, while it plays. Game thread only. */
class SWEEPSNIPE_API FVideoExport
{
public:
	/** Up to 1080 lines, and otherwise as large as the game's window. Begins with the next picture. */
	FVideoExport(UWorld& World, const FString& InFile);
	~FVideoExport();
	UE_NONCOPYABLE(FVideoExport);

	/** Records nothing more. Writing the rest takes a moment. */
	void Stop();
	/** The same, and leaves no file. */
	void Cancel();
	bool IsDone() const;
	bool HasSucceeded() const;
	const FString& GetFile() const { return File; }

	/** In the player's Videos folder, and new. */
	static FString MakeFileName(const FString& Title);
	/** The size of the video for a window of this size: at most 1080 lines, and even numbers. */
	static FIntPoint FitSize(const FIntPoint& Window);
	/** Which frame of the video a picture is, this long after the first. Last is the one before. The same as Last: it isn't needed. */
	static int64 PickFrame(double Seconds, int64 Last);
	/** From any number of channels, in the engine's order. */
	static TArray<int16> ToStereo(TConstArrayView<float> Samples, int32 Channels);

	static constexpr int32 FramesPerSecond = 60;

private:
	class FRecorder;

	FString File;
	TSharedPtr<FRecorder, ESPMode::ThreadSafe> Recorder;
	TWeakObjectPtr<UWorld> World;
	FDelegateHandle PictureHandle;
	float OldMaxFps = 0.f;
	/** Turned off meanwhile. */
	bool bOldHdr = false;
	float OldUnfocusedVolume = 0.f;
	bool bStopped = false;
};

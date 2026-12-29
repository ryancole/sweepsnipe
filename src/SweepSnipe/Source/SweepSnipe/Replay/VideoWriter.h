// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Queue.h"
#include "HAL/Runnable.h"

/**
 * Writes an MP4 with H.264 video and AAC sound, on a thread of its own, with Windows' Media Foundation. Only on Windows: elsewhere,
 * and on editions of Windows without it, it never opens.
 */
class SWEEPSNIPE_API FVideoWriter : public FRunnable
{
public:
	struct FFormat
	{
		/** Even numbers. */
		FIntPoint Size = FIntPoint::ZeroValue;
		int32 FramesPerSecond = 60;
		/** 0: no sound. It takes 44100 and 48000. */
		int32 SampleRate = 0;
	};

	/** Whether this machine can. */
	static bool IsSupported();

	FVideoWriter(const FString& InFile, const FFormat& InFormat);
	virtual ~FVideoWriter() override;
	UE_NONCOPYABLE(FVideoWriter);

	/** Pixels are BGRA, from the top. Number is where it goes, in frames: each more than the last, and the one before stays until then. From any one thread. */
	void AddFrame(TArray<uint8>&& Pixels, int64 Number);
	/** Interleaved stereo, following what came before. From any one thread. */
	void AddSound(TArray<int16>&& Samples);
	/** Too many frames wait to be written: better leave some out. */
	bool IsBehind() const { return Waiting > 20; }

	/** Nothing more comes. */
	void Finish() { bFinishing = true; }
	/** The same, and there's to be no file. */
	void Cancel() { bCancelled = true; bFinishing = true; }
	bool IsDone() const { return bDone; }
	/** Once done: whether there's a whole file. */
	bool HasSucceeded() const { return bSucceeded; }

private:
	virtual uint32 Run() override;

	struct FFrame
	{
		TArray<uint8> Pixels;
		int64 Number = 0;
	};

	const FString File;
	const FFormat Format;
	TQueue<FFrame, EQueueMode::Spsc> Frames;
	TQueue<TArray<int16>, EQueueMode::Spsc> Sounds;
	std::atomic<int32> Waiting = 0;
	std::atomic<bool> bFinishing = false;
	std::atomic<bool> bCancelled = false;
	std::atomic<bool> bDone = false;
	std::atomic<bool> bSucceeded = false;
	TUniquePtr<FRunnableThread> Thread;
};

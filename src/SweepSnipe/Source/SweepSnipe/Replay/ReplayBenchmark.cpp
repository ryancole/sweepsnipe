// Copyright Epic Games, Inc. All Rights Reserved.

#include "Replay/ReplayBenchmark.h"
#include "Engine/Engine.h"
#include "HAL/PlatformMisc.h"
#include "HighResScreenshot.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "Replay/SweepSnipeReplayController.h"
#include "Settings/GraphicsSettings.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeBenchmark, Log, All);
CSV_DEFINE_CATEGORY(SweepSnipe, true);

namespace
{
	/** Into the replay: before it, shaders and textures load and the lighting settles. */
	constexpr float WarmUpSeconds = 10.f;
	constexpr float EndSeconds = 35.f;
	constexpr int32 NumShots = 4;
	/** After a jump, before the picture: the lighting settles over many frames. */
	constexpr double SettleSeconds = 3.0;
	constexpr double AfterShotSeconds = 1.0;
}

TSharedPtr<FReplayBenchmark> FReplayBenchmark::Create()
{
#if !UE_BUILD_SHIPPING
	const TSharedRef<FReplayBenchmark> Benchmark = MakeShared<FReplayBenchmark>();
	if (FParse::Value(FCommandLine::Get(), TEXT("ReplayShots="), Benchmark->ShotFolder)
		|| FParse::Value(FCommandLine::Get(), TEXT("ReplayBenchmark="), Benchmark->CsvFile))
	{
		return Benchmark;
	}
#endif
	return nullptr;
}

void FReplayBenchmark::Tick(ASweepSnipeReplayController& Viewer)
{
	if (!bStarted)
	{
		bStarted = true;
		Viewer.Follow(0);
	}
	if (ShotFolder.IsEmpty())
	{
		TickFrames(Viewer);
	}
	else
	{
		TickShots(Viewer);
	}
}

void FReplayBenchmark::TickFrames(ASweepSnipeReplayController& Viewer)
{
#if CSV_PROFILER && !UE_BUILD_SHIPPING
	if (Written.IsValid())
	{
		if (Written.IsReady())
		{
			UE_LOG(LogSweepSnipeBenchmark, Display, TEXT("Wrote %s"), *Written.Get());
			FPlatformMisc::RequestExit(false);
			Written = {};
			CsvFile.Reset();
		}
	}
	else if (!bCapturing && !CsvFile.IsEmpty() && Viewer.GetTime() > WarmUpSeconds)
	{
		bCapturing = true;
		FCsvProfiler::Get()->BeginCapture(-1, FPaths::GetPath(CsvFile), FPaths::GetCleanFilename(CsvFile));
	}
	else if (bCapturing && (Viewer.GetTime() > EndSeconds || Viewer.IsPaused())) // It pauses at its end.
	{
		bCapturing = false;
		Written = FCsvProfiler::Get()->EndCapture();
	}
	if (bCapturing)
	{
		CSV_CUSTOM_STAT(SweepSnipe, LatencyMs, FGraphicsSettings::GetLatencyMs(), ECsvCustomStatOp::Set);
	}
#endif
}

void FReplayBenchmark::TickShots(ASweepSnipeReplayController& Viewer)
{
#if !UE_BUILD_SHIPPING
	const double Now = FPlatformTime::Seconds();
	const auto Next = [this, Now]()
	{
		++Step;
		StepTime = Now;
	};
	if (Shot == INDEX_NONE)
	{
		if (Viewer.GetTime() > WarmUpSeconds)
		{
			Shot = 0;
			Viewer.TogglePause();
		}
		return;
	}
	if (Shot >= NumShots)
	{
		FPlatformMisc::RequestExit(false);
		return;
	}
	switch (Step)
	{
	case 0:
		Viewer.GoTo(Viewer.GetTotalTime() * (Shot + 1) / (NumShots + 1));
		Next();
		break;
	case 1:
		if (Now - StepTime > SettleSeconds && !ASweepSnipeReplayController::IsJumping(*Viewer.GetWorld()))
		{
			FScreenshotRequest::RequestScreenshot(ShotFolder / FString::Printf(TEXT("%s-%d.png"), *Viewer.GetWorld()->GetMapName(), Shot), false, false);
			Next();
		}
		break;
	case 2:
		if (Now - StepTime > AfterShotSeconds)
		{
			UE_LOG(LogSweepSnipeBenchmark, Display, TEXT("Shot %d at %.1f s"), Shot, Viewer.GetTime());
			GEngine->Exec(Viewer.GetWorld(), TEXT("ProfileGPU"));
			Next();
		}
		break;
	default:
		if (Now - StepTime > AfterShotSeconds)
		{
			Step = 0;
			++Shot;
		}
	}
#endif
}

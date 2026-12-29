// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/ReplayRecorder.h"
#include "Engine/DemoNetDriver.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Replay/MatchReplay.h"
#include "ReplaySubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeRecorder, Log, All);

FReplayRecorder::~FReplayRecorder()
{
	FCoreDelegates::OnEndFrame.Remove(FrameHandle);
}

void FReplayRecorder::Start(UWorld& World, const FString& Name)
{
	Finish(World);
	if (!IsRunningDedicatedServer())
	{
		return;
	}
	bStarted = true;
	if (FParse::Param(FCommandLine::Get(), TEXT("MeasureTicks")))
	{
		Frames.Reset();
		FrameHandle = FCoreDelegates::OnEndFrame.AddRaw(this, &FReplayRecorder::MeasureFrame);
	}
	UReplaySubsystem* Replays = UGameInstance::GetSubsystem<UReplaySubsystem>(World.GetGameInstance());
	if (Replays && (!Name.IsEmpty() || FParse::Param(FCommandLine::Get(), TEXT("RecordReplays"))))
	{
		const FString Wanted = !Name.IsEmpty() ? Name : FString::Printf(TEXT("%s-%s"), *World.GetMapName(), *FDateTime::UtcNow().ToString(TEXT("%Y%m%d-%H%M%S")));
		Replays->RecordReplay(Wanted, Wanted, {}, nullptr);
		RecordingName = Replays->IsRecording() ? Wanted : FString();
		UE_LOG(LogSweepSnipeRecorder, Log, TEXT("%s %s"), RecordingName.IsEmpty() ? TEXT("Couldn't record") : TEXT("Recording"), *Wanted);
	}
}

void FReplayRecorder::Stop(UWorld& World)
{
	if (!bStarted)
	{
		return;
	}
	bStarted = false;
	if (FrameHandle.IsValid())
	{
		FCoreDelegates::OnEndFrame.Remove(FrameHandle);
		FrameHandle.Reset();
		PrintFrames();
	}
	if (UDemoNetDriver* Recording = !RecordingName.IsEmpty() ? World.GetDemoNetDriver() : nullptr)
	{
		Recording->PauseRecording(true);
	}
}

void FReplayRecorder::Tick(UWorld& World)
{
	if (!bStarted)
	{
		Finish(World);
	}
}

void FReplayRecorder::Finish(UWorld& World)
{
	Stop(World);
	if (UReplaySubsystem* Replays = !RecordingName.IsEmpty() ? UGameInstance::GetSubsystem<UReplaySubsystem>(World.GetGameInstance()) : nullptr)
	{
		Replays->StopReplay();
		UE_LOG(LogSweepSnipeRecorder, Log, TEXT("Recorded"));
	}
	RecordingName.Reset();
}

void FReplayRecorder::AddKill(UWorld& World, const SweepSnipe::Replay::FKill& Kill)
{
	if (UReplaySubsystem* Replays = bStarted && !RecordingName.IsEmpty() ? UGameInstance::GetSubsystem<UReplaySubsystem>(World.GetGameInstance()) : nullptr)
	{
		Replays->AddEvent(SweepSnipe::Replay::FKill::EventGroup, Kill.ToText(), {});
	}
}

void FReplayRecorder::MeasureFrame()
{
	Frames.Add(float((FApp::GetDeltaTime() - FApp::GetIdleTime()) * 1000.0));
}

void FReplayRecorder::PrintFrames() const
{
	if (Frames.IsEmpty())
	{
		return;
	}
	TArray<float> Sorted = Frames;
	Sorted.Sort();
	double Sum = 0.0;
	for (const float Frame : Sorted)
	{
		Sum += Frame;
	}
	const auto At = [&Sorted](double Share) { return Sorted[FMath::Min(Sorted.Num() - 1, int32(Sorted.Num() * Share))]; };
	// Straight to the output, as Shipping builds don't log.
	printf("SWEEPSNIPE TICKS %s %d frames, ms: mean %.2f, median %.2f, 95%% %.2f, 99%% %.2f, 99.9%% %.2f, max %.2f\n", RecordingName.IsEmpty() ? "not recording" : "recording",
		Sorted.Num(), Sum / Sorted.Num(), At(0.5), At(0.95), At(0.99), At(0.999), Sorted.Last());
	fflush(stdout);
}

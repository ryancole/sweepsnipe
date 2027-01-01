// Copyright Epic Games, Inc. All Rights Reserved.

#include "Replay/VideoExport.h"
#include "AudioDevice.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "HDRHelper.h"
#include "ISubmixBufferListener.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RenderingThread.h"
#include "RHIGPUReadback.h"
#include "ScreenPass.h"
#include "Slate/SlateViewportProvider.h"
#include "Widgets/SWindow.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <ShlObj.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
	/** Whether the screen gets HDR now. What the player chose stays. */
	void SetHdrOutput(bool bOn)
	{
		if (IConsoleVariable* Output = IConsoleManager::Get().FindConsoleVariable(TEXT("r.HDR.EnableHDROutput")))
		{
			Output->Set(int32(bOn), ECVF_SetByGameSetting);
		}
	}
}

/** What the rendering and audio threads use. It lives until both are done with it. */
class FVideoExport::FRecorder : public ISubmixBufferListener
{
public:
	FRecorder(const FString& File, const FVideoWriter::FFormat& InFormat) : Format(InFormat), Writer(File, InFormat)
	{
	}

	/** Rendering thread. */
	void OnPicture(const SWindow& Window, ISlateViewportProvider& Viewport)
	{
		CollectPictures(false);
		FRHITexture* BackBuffer = Viewport.GetBackBufferResource();
		if (bStopped || &Window != GameWindow || !BackBuffer || Window.GetIsHDR() || Writer.IsBehind()) // HDR takes a moment to go.
		{
			return;
		}
		const double Now = FPlatformTime::Seconds();
		if (!bBegun)
		{
			BeginTime = Now;
			bBegun = true; // Sound counts from here too.
		}
		const int64 Number = PickFrame(Now - BeginTime, LastNumber);
		if (Number == LastNumber)
		{
			return;
		}
		LastNumber = Number;

		FRHICommandListImmediate& RHICmdList = FRHICommandListExecutor::GetImmediateCommandList();
		FRDGBuilder GraphBuilder(RHICmdList);
		const FRDGTextureRef Screen = GraphBuilder.RegisterExternalTexture(CreateRenderTarget(BackBuffer, TEXT("SweepSnipeBackBuffer")));
		// Not every back buffer can be read by a shader, so a copy.
		const FIntPoint ScreenSize = Screen->Desc.Extent;
		const FRDGTextureRef Copy = GraphBuilder.CreateTexture(FRDGTextureDesc::Create2D(ScreenSize, Screen->Desc.Format, FClearValueBinding::None, TexCreate_ShaderResource), TEXT("SweepSnipeVideoCopy"));
		AddCopyTexturePass(GraphBuilder, Screen, Copy);
		const FRDGTextureRef Picture = GraphBuilder.CreateTexture(
			FRDGTextureDesc::Create2D(Format.Size, PF_B8G8R8A8, FClearValueBinding::Black, TexCreate_RenderTargetable | TexCreate_ShaderResource), TEXT("SweepSnipeVideoPicture"));
		AddDrawTexturePass(GraphBuilder, FScreenPassViewInfo(), Copy, Picture, FIntPoint::ZeroValue, ScreenSize, FIntPoint::ZeroValue, Format.Size, TStaticSamplerState<SF_Bilinear>::GetRHI());
		FReading& Reading = Readings.AddDefaulted_GetRef();
		Reading.Number = Number;
		Reading.Readback = !Spare.IsEmpty() ? Spare.Pop() : MakeUnique<FRHIGPUTextureReadback>(TEXT("SweepSnipeVideo"));
		AddEnqueueCopyPass(GraphBuilder, Reading.Readback.Get(), Picture);
		GraphBuilder.SetTextureAccessFinal(Screen, EnumHasAnyFlags(BackBuffer->GetFlags(), TexCreate_Presentable) ? ERHIAccess::Present : ERHIAccess::SRVMask);
		GraphBuilder.Execute();
	}

	/** Rendering thread. */
	void FinishPictures()
	{
		FRHICommandListExecutor::GetImmediateCommandList().BlockUntilGPUIdle();
		CollectPictures(true);
		Spare.Reset();
		Writer.Finish(); // Only now, as each picture is one more frame.
	}

	/** Audio's thread. */
	virtual void OnNewSubmixBuffer(const USoundSubmix*, float* AudioData, int32 NumSamples, int32 NumChannels, const int32 SampleRate, double) override
	{
		if (bBegun && !bStopped && SampleRate == Format.SampleRate)
		{
			Writer.AddSound(ToStereo(MakeArrayView(AudioData, NumSamples), NumChannels));
		}
	}

	virtual const FString& GetListenerName() const override
	{
		static const FString Name(TEXT("SweepSnipeVideo"));
		return Name;
	}

	const FVideoWriter::FFormat Format;
	FVideoWriter Writer;
	/** Only to compare. */
	const SWindow* GameWindow = nullptr;
	std::atomic<bool> bStopped = false;

private:
	struct FReading
	{
		TUniquePtr<FRHIGPUTextureReadback> Readback;
		int64 Number = 0;
	};

	/** Those the graphics card is done with, in order. */
	void CollectPictures(bool bAll)
	{
		while (!Readings.IsEmpty() && (bAll || Readings[0].Readback->IsReady()))
		{
			FReading Reading = MoveTemp(Readings[0]);
			Readings.RemoveAt(0);
			int32 Pitch = 0;
			if (const uint8* From = static_cast<const uint8*>(Reading.Readback->Lock(Pitch)))
			{
				TArray<uint8> Pixels;
				const int32 Row = Format.Size.X * 4;
				Pixels.SetNumUninitialized(Row * Format.Size.Y);
				for (int32 Y = 0; Y < Format.Size.Y; ++Y)
				{
					FMemory::Memcpy(&Pixels[Y * Row], From + int64(Y) * Pitch * 4, Row);
				}
				Writer.AddFrame(MoveTemp(Pixels), Reading.Number);
			}
			Reading.Readback->Unlock();
			Spare.Add(MoveTemp(Reading.Readback));
		}
	}

	TArray<FReading> Readings;
	TArray<TUniquePtr<FRHIGPUTextureReadback>> Spare;
	std::atomic<bool> bBegun = false;
	double BeginTime = 0.0;
	int64 LastNumber = -1;
};

FVideoExport::FVideoExport(UWorld& InWorld, const FString& InFile) : File(InFile), World(&InWorld)
{
	UGameViewportClient* Viewport = InWorld.GetGameViewport();
	const TSharedPtr<SWindow> Window = Viewport ? Viewport->GetWindow() : nullptr;
	if (!Window || !FVideoWriter::IsSupported())
	{
		return;
	}
	FVector2D Size;
	Viewport->GetViewportSize(Size);
	FVideoWriter::FFormat Format;
	Format.Size = FitSize(Size.IntPoint());
	Format.FramesPerSecond = FramesPerSecond;
	FAudioDevice* Audio = InWorld.GetAudioDeviceRaw();
	const int32 SampleRate = Audio ? int32(Audio->GetSampleRate()) : 0;
	Format.SampleRate = SampleRate == 44100 || SampleRate == 48000 ? SampleRate : 0;

	Recorder = MakeShared<FRecorder, ESPMode::ThreadSafe>(File, Format);
	Recorder->GameWindow = Window.Get();
	if (Format.SampleRate > 0)
	{
		Audio->RegisterSubmixBufferListener(Recorder.ToSharedRef(), Audio->GetMainSubmixObject());
	}
	PictureHandle = FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().AddLambda([Recorder = Recorder](SWindow& Drawn, ISlateViewportProvider& Provider) { Recorder->OnPicture(Drawn, Provider); });

	// The video is as screens without HDR show it. Pictures for HDR are in other colors, and would come out pale.
	bOldHdr = IsHDREnabled();
	if (bOldHdr)
	{
		SetHdrOutput(false);
	}

	// Pictures as even as can be, and sound also while the player does something else.
	OldMaxFps = GEngine->GetMaxFPS();
	GEngine->SetMaxFPS(float(FramesPerSecond));
	OldUnfocusedVolume = FApp::GetUnfocusedVolumeMultiplier();
	FApp::SetUnfocusedVolumeMultiplier(1.f);
}

FVideoExport::~FVideoExport()
{
	Stop();
}

void FVideoExport::Stop()
{
	if (bStopped || !Recorder)
	{
		return;
	}
	bStopped = true;
	Recorder->bStopped = true;
	FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().Remove(PictureHandle);
	if (FAudioDevice* Audio = World.IsValid() ? World->GetAudioDeviceRaw() : nullptr; Audio && Recorder->Format.SampleRate > 0)
	{
		Audio->UnregisterSubmixBufferListener(Recorder.ToSharedRef(), Audio->GetMainSubmixObject());
	}
	GEngine->SetMaxFPS(OldMaxFps);
	if (bOldHdr)
	{
		SetHdrOutput(true);
	}
	FApp::SetUnfocusedVolumeMultiplier(OldUnfocusedVolume);
	ENQUEUE_RENDER_COMMAND(SweepSnipeFinishVideo)([Recorder = Recorder](FRHICommandListImmediate&) { Recorder->FinishPictures(); });
}

void FVideoExport::Cancel()
{
	if (Recorder)
	{
		Recorder->Writer.Cancel();
	}
	Stop();
}

bool FVideoExport::IsDone() const
{
	return !Recorder || Recorder->Writer.IsDone();
}

bool FVideoExport::HasSucceeded() const
{
	return Recorder && Recorder->Writer.HasSucceeded();
}

FString FVideoExport::MakeFileName(const FString& Title)
{
	FString Folder;
#if PLATFORM_WINDOWS
	if (PWSTR Path = nullptr; SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Videos, 0, nullptr, &Path)))
	{
		Folder = Path;
		CoTaskMemFree(Path);
	}
#endif
	if (Folder.IsEmpty())
	{
		Folder = FPlatformProcess::UserDir();
	}
	const FString Base = Folder / TEXT("Sweep Snipe") / FString::Printf(TEXT("%s %s"), *FPaths::MakeValidFileName(Title), *FDateTime::Now().ToString(TEXT("%Y-%m-%d %H.%M.%S")));
	return Base + TEXT(".mp4");
}

FIntPoint FVideoExport::FitSize(const FIntPoint& Window)
{
	constexpr int32 MaxHeight = 1080;
	const double Scale = Window.Y > MaxHeight ? double(MaxHeight) / Window.Y : 1.0;
	const auto Even = [Scale](int32 Length) { return FMath::Max(FMath::FloorToInt32(Length * Scale / 2.0 + 0.01) * 2, 64); };
	// Its encoders take no more than 4096 across.
	return FIntPoint(FMath::Min(Even(Window.X), 4096), Even(Window.Y));
}

int64 FVideoExport::PickFrame(double Seconds, int64 Last)
{
	// Pictures come at about the video's rate, but never exactly. As long as they aren't far off, each is the next frame.
	const double At = Seconds * FramesPerSecond;
	return At < double(Last) - 0.5 ? Last : At > double(Last) + 2.5 ? FMath::RoundToInt64(At) : Last + 1;
}

TArray<int16> FVideoExport::ToStereo(TConstArrayView<float> Samples, int32 Channels)
{
	TArray<int16> Stereo;
	if (Channels <= 0)
	{
		return Stereo;
	}
	const int32 Frames = Samples.Num() / Channels;
	Stereo.SetNumUninitialized(Frames * 2);
	for (int32 Frame = 0; Frame < Frames; ++Frame)
	{
		const float* From = &Samples[Frame * Channels];
		float Left = From[0];
		float Right = Channels > 1 ? From[1] : From[0];
		if (Channels >= 6) // Front left and right, center, bass, then pairs.
		{
			Left += 0.707f * From[2];
			Right += 0.707f * From[2];
			for (int32 Channel = 4; Channel + 1 < Channels; Channel += 2)
			{
				Left += 0.707f * From[Channel];
				Right += 0.707f * From[Channel + 1];
			}
		}
		Stereo[Frame * 2] = int16(FMath::Clamp(Left, -1.f, 1.f) * 32767.f);
		Stereo[Frame * 2 + 1] = int16(FMath::Clamp(Right, -1.f, 1.f) * 32767.f);
	}
	return Stereo;
}

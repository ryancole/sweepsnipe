// Copyright Epic Games, Inc. All Rights Reserved.

#include "Replay/VideoWriter.h"
#include "HAL/FileManager.h"
#include "HAL/RunnableThread.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeVideo, Log, All);

#if PLATFORM_WINDOWS

#include "Microsoft/COMPointer.h"
#include "Windows/WindowsPlatformMisc.h"
#include "Windows/AllowWindowsPlatformTypes.h"
THIRD_PARTY_INCLUDES_START
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <codecapi.h>
THIRD_PARTY_INCLUDES_END

namespace
{
	/** Media Foundation counts time in 100 ns. */
	constexpr int64 TicksPerSecond = 10'000'000;
	constexpr int32 SoundBytesPerSecond = 24000; // 192 kbit/s, the most its AAC encoder takes.

	class FMp4
	{
	public:
		FMp4(const FString& File, const FVideoWriter::FFormat& InFormat) : Format(InFormat)
		{
			TComPtr<IMFAttributes> Attributes;
			TComPtr<IMFMediaType> Out;
			TComPtr<IMFMediaType> In;
			// The graphics card's encoder, if it has one. It never waits for the other stream, as this thread writes both.
			Check(MFCreateAttributes(&Attributes, 2));
			Check([&]() { return Attributes->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, 1); });
			Check([&]() { return Attributes->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, 1); });
			Check([&]() { return MFCreateSinkWriterFromURL(*File, nullptr, Attributes, &Writer); });

			const uint32 Width = Format.Size.X;
			const uint32 Height = Format.Size.Y;
			const auto Describe = [&](IMFMediaType* Type, const GUID& Subtype)
			{
				Check([&]() { return Type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video); });
				Check([&]() { return Type->SetGUID(MF_MT_SUBTYPE, Subtype); });
				Check([&]() { return Type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive); });
				Check([&]() { return MFSetAttributeSize(Type, MF_MT_FRAME_SIZE, Width, Height); });
				Check([&]() { return MFSetAttributeRatio(Type, MF_MT_FRAME_RATE, Format.FramesPerSecond, 1); });
				Check([&]() { return MFSetAttributeRatio(Type, MF_MT_PIXEL_ASPECT_RATIO, 1, 1); });
			};
			Check([&]() { return MFCreateMediaType(&Out); });
			Describe(Out, MFVideoFormat_H264);
			// About 20 Mbit/s for 1080p at 60 frames a second: these pictures move a lot.
			Check([&]() { return Out->SetUINT32(MF_MT_AVG_BITRATE, uint32(0.16 * Width * Height * Format.FramesPerSecond)); });
			Check([&]() { return Out->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High); });
			Check([&]() { return Out->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709); });
			Check([&]() { return Out->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709); });
			Check([&]() { return Out->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709); });
			Check([&]() { return Out->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235); });
			Check([&]() { return Writer->AddStream(Out, &VideoStream); });
			Check([&]() { return MFCreateMediaType(&In); });
			Describe(In, MFVideoFormat_RGB32);
			Check([&]() { return In->SetUINT32(MF_MT_DEFAULT_STRIDE, Width * 4); }); // From the top; otherwise it's upside down.
			Check([&]() { return Writer->SetInputMediaType(VideoStream, In, nullptr); });

			if (Format.SampleRate > 0)
			{
				const auto DescribeSound = [&](IMFMediaType* Type, const GUID& Subtype)
				{
					Check([&]() { return Type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio); });
					Check([&]() { return Type->SetGUID(MF_MT_SUBTYPE, Subtype); });
					Check([&]() { return Type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16); });
					Check([&]() { return Type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, Format.SampleRate); });
					Check([&]() { return Type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2); });
				};
				TComPtr<IMFMediaType> SoundOut;
				TComPtr<IMFMediaType> SoundIn;
				Check([&]() { return MFCreateMediaType(&SoundOut); });
				DescribeSound(SoundOut, MFAudioFormat_AAC);
				Check([&]() { return SoundOut->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, SoundBytesPerSecond); });
				Check([&]() { return Writer->AddStream(SoundOut, &SoundStream); });
				Check([&]() { return MFCreateMediaType(&SoundIn); });
				DescribeSound(SoundIn, MFAudioFormat_PCM);
				Check([&]() { return SoundIn->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4); });
				Check([&]() { return SoundIn->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 4 * Format.SampleRate); });
				Check([&]() { return Writer->SetInputMediaType(SoundStream, SoundIn, nullptr); });
			}
			Check([&]() { return Writer->BeginWriting(); });
		}

		bool IsOk() const { return SUCCEEDED(Result); }

		void WriteFrame(const TArray<uint8>& Pixels, int64 Number, int64 NextNumber)
		{
			const int64 Start = Number * TicksPerSecond / Format.FramesPerSecond;
			Write(VideoStream, Pixels.GetData(), Pixels.Num(), Start, NextNumber * TicksPerSecond / Format.FramesPerSecond - Start);
		}

		void WriteSound(const TArray<int16>& Samples)
		{
			const int64 Start = SoundFrames * TicksPerSecond / Format.SampleRate;
			SoundFrames += Samples.Num() / 2;
			Write(SoundStream, Samples.GetData(), Samples.NumBytes(), Start, SoundFrames * TicksPerSecond / Format.SampleRate - Start);
		}

		bool Finish()
		{
			Check([&]() { return Writer->Finalize(); });
			return IsOk();
		}

	private:
		void Write(DWORD Stream, const void* Data, int32 Bytes, int64 Start, int64 Duration)
		{
			TComPtr<IMFMediaBuffer> Buffer;
			TComPtr<IMFSample> Sample;
			Check([&]() { return MFCreateMemoryBuffer(Bytes, &Buffer); });
			Check([&]()
			{
				BYTE* To = nullptr;
				const HRESULT Locked = Buffer->Lock(&To, nullptr, nullptr);
				if (SUCCEEDED(Locked))
				{
					FMemory::Memcpy(To, Data, Bytes);
					Buffer->Unlock();
				}
				return Locked;
			});
			Check([&]() { return Buffer->SetCurrentLength(Bytes); });
			Check([&]() { return MFCreateSample(&Sample); });
			Check([&]() { return Sample->AddBuffer(Buffer); });
			Check([&]() { return Sample->SetSampleTime(Start); });
			Check([&]() { return Sample->SetSampleDuration(Duration); });
			Check([&]() { return Writer->WriteSample(Stream, Sample); });
		}

		void Check(HRESULT New)
		{
			if (SUCCEEDED(Result) && FAILED(New))
			{
				Result = New;
				UE_LOG(LogSweepSnipeVideo, Warning, TEXT("Media Foundation error 0x%08x"), uint32(New));
			}
		}

		/** Does nothing after an error. */
		template <typename F>
		void Check(F&& Step) requires std::is_invocable_v<F>
		{
			if (SUCCEEDED(Result))
			{
				Check(HRESULT(Step()));
			}
		}

		const FVideoWriter::FFormat Format;
		TComPtr<IMFSinkWriter> Writer;
		DWORD VideoStream = 0;
		DWORD SoundStream = 0;
		int64 SoundFrames = 0;
		HRESULT Result = S_OK;
	};
}

bool FVideoWriter::IsSupported()
{
	// Not on the N editions of Windows. We link to them in a way that lets the game start without.
	static const bool bSupported = FPlatformProcess::GetDllHandle(TEXT("mfplat.dll")) && FPlatformProcess::GetDllHandle(TEXT("mfreadwrite.dll"));
	return bSupported;
}

uint32 FVideoWriter::Run()
{
	const bool bCom = FWindowsPlatformMisc::CoInitialize(ECOMModel::Multithreaded);
	if (IsSupported() && SUCCEEDED(MFStartup(MF_VERSION)))
	{
		{
			FMp4 Mp4(File, Format);
			// Each frame is written once it's known when the next one comes.
			TOptional<FFrame> Last;
			while (Mp4.IsOk() && !bCancelled)
			{
				const bool bWasFinishing = bFinishing; // Before looking, so that nothing is missed.
				bool bIdle = true;
				if (TArray<int16> Samples; Sounds.Dequeue(Samples))
				{
					bIdle = false;
					Mp4.WriteSound(Samples);
				}
				if (FFrame Frame; Frames.Dequeue(Frame))
				{
					bIdle = false;
					if (Last)
					{
						Mp4.WriteFrame(Last->Pixels, Last->Number, Frame.Number);
					}
					Last = MoveTemp(Frame);
					--Waiting;
				}
				if (bIdle)
				{
					if (bWasFinishing)
					{
						break;
					}
					FPlatformProcess::Sleep(0.002f);
				}
			}
			if (Last && !bCancelled)
			{
				Mp4.WriteFrame(Last->Pixels, Last->Number, Last->Number + 1);
			}
			bSucceeded = Last && !bCancelled && Mp4.Finish();
		}
		MFShutdown();
	}
	if (bCom)
	{
		FWindowsPlatformMisc::CoUninitialize();
	}
	if (!bSucceeded)
	{
		IFileManager::Get().Delete(*File, false, false, true);
	}
	bDone = true;
	return 0;
}

#include "Windows/HideWindowsPlatformTypes.h"

#else

bool FVideoWriter::IsSupported()
{
	return false;
}

uint32 FVideoWriter::Run()
{
	bDone = true;
	return 0;
}

#endif

FVideoWriter::FVideoWriter(const FString& InFile, const FFormat& InFormat) : File(FPaths::ConvertRelativePathToFull(InFile)), Format(InFormat)
{
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	Thread.Reset(FRunnableThread::Create(this, TEXT("SweepSnipeVideo"), 0, TPri_BelowNormal));
	bDone = !Thread;
}

FVideoWriter::~FVideoWriter()
{
	Finish();
	if (Thread)
	{
		Thread->WaitForCompletion();
	}
}

void FVideoWriter::AddFrame(TArray<uint8>&& Pixels, int64 Number)
{
	++Waiting;
	Frames.Enqueue(FFrame{ MoveTemp(Pixels), Number });
}

void FVideoWriter::AddSound(TArray<int16>&& Samples)
{
	Sounds.Enqueue(MoveTemp(Samples));
}

// Copyright Epic Games, Inc. All Rights Reserved.

#include "BinauralSpatialization.h"

DEFINE_LOG_CATEGORY_STATIC(LogBinauralAudio, Log, All);

namespace
{
	/**
	 * Keeps the faintest footstep as easy to hear over the ambience as the engine's panning does. From an average direction,
	 * sounds are 2 dB louder than panned. scripts/audio/check_binaural.py has the same number, and measures both.
	 */
	constexpr float Gain = 0.9f;

	/** The HRTF can more than double the peak of a blast. No sound gets past this, about what the loudest reach when panned. */
	constexpr float Ceiling = 0.95f;
}

FBinauralSpatialization::~FBinauralSpatialization()
{
	Shutdown();
}

void FBinauralSpatialization::Initialize(const FAudioPluginInitializationParams Params)
{
	Shutdown();
	const double Start = FPlatformTime::Seconds();
	NumFrames = Params.BufferLength;

	IPLContextSettings ContextSettings{};
	ContextSettings.version = STEAMAUDIO_VERSION;
	ContextSettings.simdLevel = IPL_SIMDLEVEL_AVX2; // At most. Wider ones can slow the processor's clock.
	IPLAudioSettings AudioSettings{};
	AudioSettings.samplingRate = Params.SampleRate;
	AudioSettings.frameSize = NumFrames;
	IPLHRTFSettings HrtfSettings{};
	HrtfSettings.type = IPL_HRTFTYPE_DEFAULT;
	HrtfSettings.volume = 1.f;
	HrtfSettings.normType = IPL_HRTFNORMTYPE_RMS; // So that nobody is quieter for being behind.
	if (iplContextCreate(&ContextSettings, &Context) != IPL_STATUS_SUCCESS || iplHRTFCreate(Context, &AudioSettings, &HrtfSettings, &Hrtf) != IPL_STATUS_SUCCESS)
	{
		UE_LOG(LogBinauralAudio, Error, TEXT("Steam Audio doesn't start: headphones get ordinary panning"));
		Shutdown();
		return;
	}

	// All of them now, so that no sound has to wait for memory.
	Sources.SetNum(Params.NumSources);
	IPLBinauralEffectSettings EffectSettings{};
	EffectSettings.hrtf = Hrtf;
	for (FSource& Source : Sources)
	{
		if (iplBinauralEffectCreate(Context, &AudioSettings, &EffectSettings, &Source.Effect) != IPL_STATUS_SUCCESS)
		{
			Source.Effect = nullptr;
		}
		Source.Ears.SetNumZeroed(2 * NumFrames);
		Source.Mono.SetNumZeroed(NumFrames);
	}
	UE_LOG(LogBinauralAudio, Log, TEXT("Ready for %d sounds of %d frames, in %.0f ms"), Sources.Num(), NumFrames, 1000.0 * (FPlatformTime::Seconds() - Start));
}

void FBinauralSpatialization::Shutdown()
{
	for (FSource& Source : Sources)
	{
		iplBinauralEffectRelease(&Source.Effect);
	}
	Sources.Empty();
	iplHRTFRelease(&Hrtf);
	iplContextRelease(&Context);
}

void FBinauralSpatialization::OnInitSource(const uint32 SourceId, const FName&, USpatializationPluginSourceSettingsBase*)
{
	if (Sources.IsValidIndex(SourceId) && Sources[SourceId].Effect)
	{
		Sources[SourceId].Limit = 1.f;
		iplBinauralEffectReset(Sources[SourceId].Effect); // Or it would begin with the end of the one before.
	}
}

void FBinauralSpatialization::ProcessAudio(const FAudioPluginSourceInputData& Input, FAudioPluginSourceOutputData& Output)
{
	float* In = Input.AudioBuffer->GetData();
	float* Out = Output.AudioBuffer.GetData();
	FSource* Source = Sources.IsValidIndex(Input.SourceId) ? &Sources[Input.SourceId] : nullptr;
	if (!Source || !Source->Effect || Input.NumChannels < 1 || Input.NumChannels > 2 || Input.AudioBuffer->Num() != Input.NumChannels * NumFrames || Output.AudioBuffer.Num() != 2 * NumFrames)
	{
		// From straight ahead, rather than silence.
		for (int32 Frame = 0; Frame < Input.AudioBuffer->Num() / Input.NumChannels && 2 * Frame + 1 < Output.AudioBuffer.Num(); ++Frame)
		{
			Out[2 * Frame] = Out[2 * Frame + 1] = 0.5f * In[Frame * Input.NumChannels];
		}
		return;
	}

	if (Input.NumChannels == 2)
	{
		// From one place. Both at full level, as the engine pans them.
		for (int32 Frame = 0; Frame < NumFrames; ++Frame)
		{
			Source->Mono[Frame] = In[2 * Frame] + In[2 * Frame + 1];
		}
		In = Source->Mono.GetData();
	}

	// The engine gives (up, right, back), and Steam Audio wants (right, up, back).
	const FVector& Direction = Input.SpatializationParams->EmitterPosition;
	IPLBinauralEffectParams Params{};
	Params.direction = Direction.IsNearlyZero() ? IPLVector3{ 0.f, 0.f, -1.f } : IPLVector3{ float(Direction.Y), float(Direction.X), float(Direction.Z) };
	Params.interpolation = IPL_HRTFINTERPOLATION_BILINEAR; // Smooth as the player looks round.
	Params.spatialBlend = 1.f - FMath::Clamp(Input.SpatializationParams->NonSpatializedAmount, 0.f, 1.f);
	Params.hrtf = Hrtf;

	float* Ears[] = { Source->Ears.GetData(), Source->Ears.GetData() + NumFrames };
	IPLAudioBuffer InBuffer{ 1, NumFrames, &In };
	IPLAudioBuffer OutBuffer{ 2, NumFrames, Ears };
	iplBinauralEffectApply(Source->Effect, &Params, &InBuffer, &OutBuffer);

	float Peak = 0.f;
	for (const float Sample : Source->Ears)
	{
		Peak = FMath::Max(Peak, FMath::Abs(Sample));
	}
	// Down at once, both ears alike, and back up over a block.
	const float Limit = Gain * Peak > Ceiling ? Ceiling / (Gain * Peak) : 1.f;
	float Volume = Gain * FMath::Min(Source->Limit, Limit);
	const float Step = (Gain * Limit - Volume) / NumFrames;
	Source->Limit = Limit;
	for (int32 Frame = 0; Frame < NumFrames; ++Frame)
	{
		Out[2 * Frame] = Volume * Ears[0][Frame];
		Out[2 * Frame + 1] = Volume * Ears[1][Frame];
		Volume += Step;
	}
}

TAudioSpatializationPtr FBinauralSpatializationFactory::CreateNewSpatializationPlugin(FAudioDevice*)
{
	return TAudioSpatializationPtr(new FBinauralSpatialization());
}

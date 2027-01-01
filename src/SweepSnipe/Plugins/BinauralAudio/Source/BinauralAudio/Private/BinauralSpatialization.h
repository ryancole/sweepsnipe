// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "IAudioExtensionPlugin.h"
#include "phonon.h"

/**
 * Turns each sound, in mono or stereo, into what reaches the two ears from its direction, through a measured head (an HRTF). The engine has
 * faded it with distance and muffled it behind walls before this, and mixes the result and sends it to the reverb after it.
 */
class FBinauralSpatialization : public IAudioSpatialization
{
public:
	virtual ~FBinauralSpatialization() override;

	virtual void Initialize(const FAudioPluginInitializationParams Params) override;
	virtual void Shutdown() override;
	virtual bool IsSpatializationEffectInitialized() const override { return Hrtf != nullptr; }
	virtual void OnInitSource(const uint32 SourceId, const FName& AudioComponentUserId, USpatializationPluginSourceSettingsBase* Settings) override;
	/** Called from several threads at once, each with its own source. */
	virtual void ProcessAudio(const FAudioPluginSourceInputData& Input, FAudioPluginSourceOutputData& Output) override;

private:
	struct FSource
	{
		IPLBinauralEffect Effect = nullptr;
		/** What the left ear hears, then the right. */
		TArray<float> Ears;
		/** A stereo sound's two sides together. */
		TArray<float> Mono;
		/** How far the last block was turned down to stay within the ceiling. */
		float Limit = 1.f;
	};

	IPLContext Context = nullptr;
	IPLHRTF Hrtf = nullptr;
	int32 NumFrames = 0;
	TArray<FSource> Sources;
};

/** The name of this is the SpatializationPlugin in DefaultEngine.ini. */
class FBinauralSpatializationFactory : public IAudioSpatializationFactory
{
public:
	virtual FString GetDisplayName() override { return TEXT("Binaural Audio"); }
	virtual bool SupportsPlatform(const FString& PlatformName) override { return PlatformName == TEXT("Windows"); }
	virtual int32 GetMaxSupportedChannels() override { return 2; }
	virtual TAudioSpatializationPtr CreateNewSpatializationPlugin(FAudioDevice* Device) override;
};

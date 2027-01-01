// Copyright Epic Games, Inc. All Rights Reserved.

#include "BinauralSpatialization.h"
#include "Features/IModularFeatures.h"
#include "HAL/PlatformProcess.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"

/** Offers the engine the plugin, unless its library is missing: then sounds are panned as without it. */
class FBinauralAudioModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		// Packaged games have it in the same place.
		Library = FPlatformProcess::GetDllHandle(*(FPaths::ProjectPluginsDir() / TEXT("BinauralAudio/Source/ThirdParty/SteamAudio/Win64/phonon.dll")));
		if (Library)
		{
			IModularFeatures::Get().RegisterModularFeature(IAudioSpatializationFactory::GetModularFeatureName(), &Factory);
		}
	}

	virtual void ShutdownModule() override
	{
		// The library stays loaded: a sound device may still be closing.
		if (Library)
		{
			IModularFeatures::Get().UnregisterModularFeature(IAudioSpatializationFactory::GetModularFeatureName(), &Factory);
		}
	}

private:
	void* Library = nullptr;
	FBinauralSpatializationFactory Factory;
};

IMPLEMENT_MODULE(FBinauralAudioModule, BinauralAudio)

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Settings/PlayerSettings.h"
#include "AudioDevice.h"
#include "AudioDeviceManager.h"
#include "AudioPluginUtilities.h"
#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"

void UPlayerSettings::SetSensitivity(float New)
{
	Sensitivity = Clean(FMath::GridSnap(New, SensitivityStep), MinSensitivity, MaxSensitivity);
}

void UPlayerSettings::SetVolume(float New)
{
	Volume = Clean(FMath::GridSnap(New, VolumeStep), 0.f, 1.f);
	ApplyVolume();
}

void UPlayerSettings::SetMusicVolume(float New)
{
	MusicVolume = Clean(FMath::GridSnap(New, VolumeStep), 0.f, 1.f); // UMenuMusicSubsystem and UMatchMusicSubsystem follow it.
}

void UPlayerSettings::SetAmbienceVolume(float New)
{
	AmbienceVolume = Clean(FMath::GridSnap(New, VolumeStep), 0.f, 1.f); // UAmbienceSubsystem follows it.
}

void UPlayerSettings::SetAnnouncerVolume(float New)
{
	AnnouncerVolume = Clean(FMath::GridSnap(New, VolumeStep), 0.f, 1.f);
}

void UPlayerSettings::SetBinaural(bool bNew)
{
	bBinaural = bNew;
	ApplyBinaural();
}

bool UPlayerSettings::HasBinaural()
{
	return AudioPluginUtilities::GetDesiredSpatializationPlugin() != nullptr;
}

void UPlayerSettings::ApplyBinaural() const
{
	// The attenuations ask for the plugin (set_binaural.py), and this overrules them all.
	if (IConsoleVariable* Disable = IConsoleManager::Get().FindConsoleVariable(TEXT("au.DisableBinauralSpatialization")))
	{
		Disable->Set(bBinaural ? 0 : 1, ECVF_SetByCode);
	}
}

void UPlayerSettings::ApplyVolume() const
{
	if (FAudioDeviceManager* Devices = GEngine ? GEngine->GetAudioDeviceManager() : nullptr)
	{
		Devices->IterateOverAllDevices([Level = GetVolume()](Audio::FDeviceId, FAudioDevice* Device) { Device->SetTransientPrimaryVolume(Level); });
	}
}

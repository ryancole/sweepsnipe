// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "PlayerSettings.generated.h"

/** NVIDIA Reflex: whether the game waits for the graphics card before it reads the mouse, so that a frame shows newer input. */
UENUM()
enum class ELowLatency : uint8
{
	Off,
	On,
	/** Also keeps the card's clock up when the processor is what holds it back. Takes more power. */
	Boost,
	MAX UMETA(Hidden)
};

/**
 * What this player chose for the mouse and the sound, kept in their GameUserSettings.ini. Changes count at once; call
 * SaveConfig to keep them. Their keys are in UKeyBinds, voice chat in UVoiceChatSettings, and graphics in the engine's
 * UGameUserSettings.
 */
UCLASS(Config = GameUserSettings)
class SWEEPSNIPE_API UPlayerSettings : public UObject
{
	GENERATED_BODY()

public:
	static constexpr float MinSensitivity = 0.05f;
	static constexpr float MaxSensitivity = 4.f;
	/** Changes are rounded to this. */
	static constexpr float SensitivityStep = 0.05f;
	static constexpr float VolumeStep = 0.05f;

	static UPlayerSettings& Get() { return *GetMutableDefault<UPlayerSettings>(); }

	/** Multiplies USweepSnipeSettings::MouseSensitivity. */
	float GetSensitivity() const { return Clean(Sensitivity, MinSensitivity, MaxSensitivity); }
	void SetSensitivity(float New);

	/** Of everything, voices included. 0 to 1. */
	float GetVolume() const { return Clean(Volume, 0.f, 1.f); }
	void SetVolume(float New);

	/** Of the music, in the menu and in matches, on top of the volume. 0 to 1. */
	float GetMusicVolume() const { return Clean(MusicVolume, 0.f, 1.f); }
	void SetMusicVolume(float New);

	/** Of the maps' ambience, on top of the volume. 0 to 1. */
	float GetAmbienceVolume() const { return Clean(AmbienceVolume, 0.f, 1.f); }
	void SetAmbienceVolume(float New);

	/** Of the announcer, on top of the volume. 0 to 1. */
	float GetAnnouncerVolume() const { return Clean(AnnouncerVolume, 0.f, 1.f); }
	void SetAnnouncerVolume(float New);

	/** Whether sounds from a place are filtered as a head and ears do, for headphones. Without the plugin it does nothing. */
	bool IsBinaural() const { return bBinaural; }
	void SetBinaural(bool bNew);
	/** Whether this build and platform have the plugin. */
	static bool HasBinaural();

	/** FGraphicsSettings applies it. */
	ELowLatency GetLowLatency() const { return LowLatency < ELowLatency::MAX ? LowLatency : ELowLatency::On; }
	void SetLowLatency(ELowLatency New) { LowLatency = New; }

	/** Tells the sound devices the volume. The game does this as it starts, and SetVolume after that. */
	void ApplyVolume() const;

	/**
	 * Tells the engine whether to use the plugin, at the same moments. It counts for sounds that start from then on: whatever
	 * plays for long has to start again (UAmbienceSubsystem, UPlayerVoiceComponent and ARocket do).
	 */
	void ApplyBinaural() const;

private:
	/** The file can be edited by hand. */
	static float Clean(float Value, float Min, float Max) { return FMath::IsFinite(Value) ? FMath::Clamp(Value, Min, Max) : 1.f; }

	UPROPERTY(Config)
	float Sensitivity = 1.f;

	UPROPERTY(Config)
	float Volume = 1.f;

	UPROPERTY(Config)
	float MusicVolume = 1.f;

	UPROPERTY(Config)
	float AmbienceVolume = 1.f;

	UPROPERTY(Config)
	float AnnouncerVolume = 1.f;

	/** Off, as it sounds wrong on speakers. */
	UPROPERTY(Config)
	bool bBinaural = false;

	UPROPERTY(Config)
	ELowLatency LowLatency = ELowLatency::On;
};

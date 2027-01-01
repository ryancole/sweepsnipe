// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SettingsRows.h"
#include "Online/VoiceChat.h"
#include "Settings/GraphicsSettings.h"
#include "Settings/PlayerSettings.h"
#include "UI/MenuStyle.h"

#define LOCTEXT_NAMESPACE "SweepSnipeSettings"

using namespace SweepSnipe;

namespace
{
	/** A slider for one of UPlayerSettings' numbers. */
	TSharedRef<SMenuButton> MakeSlider(const FText& Label, float Min, float Max, float Step, float (UPlayerSettings::*Getter)() const, void (UPlayerSettings::*Setter)(float),
		TFunction<FText(float)> ToText)
	{
		return SNew(SMenuButton).Label(Label)
			.Value_Lambda([Getter, ToText]() { return ToText((UPlayerSettings::Get().*Getter)()); })
			.SliderValue_Lambda([Getter, Min, Max]() { return ((UPlayerSettings::Get().*Getter)() - Min) / (Max - Min); })
			.OnSlide_Lambda([Setter, Min, Max](float Value) { (UPlayerSettings::Get().*Setter)(Min + Value * (Max - Min)); })
			.OnSlideEnd_Lambda([]() { UPlayerSettings::Get().SaveConfig(); })
			.OnStep_Lambda([Getter, Setter, Step](int32 Direction)
			{
				UPlayerSettings& Settings = UPlayerSettings::Get();
				(Settings.*Setter)((Settings.*Getter)() + Direction * Step);
				Settings.SaveConfig();
			});
	}

	FText ToPercent(float Value)
	{
		return FText::AsPercent(Value);
	}
}

FText SettingsRows::MouseTitle() { return LOCTEXT("MouseSection", "MOUSE"); }
FText SettingsRows::SoundTitle() { return LOCTEXT("SoundSection", "SOUND"); }
FText SettingsRows::GraphicsTitle() { return LOCTEXT("GraphicsSection", "GRAPHICS"); }

TArray<TSharedRef<SMenuButton>> SettingsRows::Mouse()
{
	return {
		MakeSlider(LOCTEXT("Sensitivity", "Sensitivity"), UPlayerSettings::MinSensitivity, UPlayerSettings::MaxSensitivity, UPlayerSettings::SensitivityStep,
			&UPlayerSettings::GetSensitivity, &UPlayerSettings::SetSensitivity, [](float Value)
			{
				FNumberFormattingOptions Format;
				Format.SetMinimumFractionalDigits(2).SetMaximumFractionalDigits(2);
				return FText::AsNumber(Value, &Format);
			}),
	};
}

TArray<TSharedRef<SMenuButton>> SettingsRows::Sound()
{
	TArray<TSharedRef<SMenuButton>> Rows = {
		MakeSlider(LOCTEXT("Volume", "Volume"), 0.f, 1.f, UPlayerSettings::VolumeStep, &UPlayerSettings::GetVolume, &UPlayerSettings::SetVolume, &ToPercent),
		MakeSlider(LOCTEXT("MusicVolume", "Music"), 0.f, 1.f, UPlayerSettings::VolumeStep, &UPlayerSettings::GetMusicVolume, &UPlayerSettings::SetMusicVolume, &ToPercent),
		MakeSlider(LOCTEXT("AmbienceVolume", "Ambience"), 0.f, 1.f, UPlayerSettings::VolumeStep, &UPlayerSettings::GetAmbienceVolume, &UPlayerSettings::SetAmbienceVolume, &ToPercent),
		MakeSlider(LOCTEXT("AnnouncerVolume", "Announcer"), 0.f, 1.f, UPlayerSettings::VolumeStep, &UPlayerSettings::GetAnnouncerVolume, &UPlayerSettings::SetAnnouncerVolume, &ToPercent),
	};
	if (UPlayerSettings::HasBinaural())
	{
		Rows.Add(SNew(SMenuButton).Label(LOCTEXT("Binaural", "Headphones (binaural)")).Detail(LOCTEXT("BinauralDetail", "Hear what's behind, above and below"))
			.Value_Lambda([]() { return UPlayerSettings::Get().IsBinaural() ? LOCTEXT("On", "On") : LOCTEXT("Off", "Off"); })
			.OnStep_Lambda([](int32)
			{
				UPlayerSettings& Settings = UPlayerSettings::Get();
				Settings.SetBinaural(!Settings.IsBinaural());
				Settings.SaveConfig();
			}));
	}
	Rows.Add(
		SNew(SMenuButton).Label(LOCTEXT("VoiceChat", "Voice chat")).Detail(LOCTEXT("VoiceChatDetail", "In every lobby and match"))
			.Value_Static(&UVoiceChatSettings::GetModeText)
			.OnStep_Lambda([](int32 Direction)
			{
				constexpr int32 Num = int32(EVoiceMode::Off) + 1;
				UVoiceChatSettings::SetMode(EVoiceMode((int32(UVoiceChatSettings::GetMode()) + Direction + Num) % Num));
			}));
	return Rows;
}

TArray<TSharedRef<SMenuButton>> SettingsRows::Graphics()
{
	const TSharedRef<FGraphicsSettings> Window = MakeShared<FGraphicsSettings>();
	const TSharedRef<SMenuButton> Resolution = SNew(SMenuButton).Label(LOCTEXT("Resolution", "Resolution"))
		.Value_Lambda([Window]() { return Window->GetResolutionText(); })
		.OnStep_Lambda([Window](int32 Direction) { Window->StepResolution(Direction); });
	Resolution->SetEnabled(TAttribute<bool>::CreateLambda([Window]() { return Window->CanChangeResolution(); }));
	const TSharedRef<SMenuButton> Apply = SNew(SMenuButton).Label(LOCTEXT("ApplyWindow", "Apply display and resolution"))
		.Value(FText::GetEmpty())
		.OnClicked_Lambda([Window]() { Window->ApplyWindow(); });
	Apply->SetEnabled(TAttribute<bool>::CreateLambda([Window]() { return Window->HasWindowChanges(); }));
	// Always there, so that players whose screen has it find out what it takes.
	const TSharedRef<SMenuButton> Hdr = SNew(SMenuButton).Label(LOCTEXT("Hdr", "HDR")).Detail(LOCTEXT("HdrDetail", "For screens that have it, turned on in Windows too"))
		.Value_Static(&FGraphicsSettings::GetHdrText)
		.OnStep_Lambda([](int32) { FGraphicsSettings::SetHdr(!FGraphicsSettings::IsHdrOn()); });
	Hdr->SetEnabled(TAttribute<bool>::CreateStatic(&FGraphicsSettings::HasHdr));
	TArray<TSharedRef<SMenuButton>> Rows = {
		SNew(SMenuButton).Label(LOCTEXT("Quality", "Quality"))
			.Value_Static(&FGraphicsSettings::GetQualityText)
			.OnStep_Lambda([](int32 Direction) { FGraphicsSettings::SetQuality(FGraphicsSettings::StepQuality(FGraphicsSettings::GetQuality(), Direction)); }),
		SNew(SMenuButton).Label(LOCTEXT("VSync", "Vertical sync"))
			.Value_Lambda([]() { return FGraphicsSettings::IsVSyncOn() ? LOCTEXT("On", "On") : LOCTEXT("Off", "Off"); })
			.OnStep_Lambda([](int32) { FGraphicsSettings::SetVSync(!FGraphicsSettings::IsVSyncOn()); }),
		SNew(SMenuButton).Label(LOCTEXT("FrameRateLimit", "Frame rate limit"))
			.Value_Static(&FGraphicsSettings::GetFrameRateLimitText)
			.OnStep_Lambda([](int32 Direction) { FGraphicsSettings::SetFrameRateLimit(FGraphicsSettings::StepFrameRateLimit(FGraphicsSettings::GetFrameRateLimit(), Direction)); }),
	};
	if (FGraphicsSettings::HasLowLatency())
	{
		Rows.Add(SNew(SMenuButton).Label(LOCTEXT("LowLatency", "NVIDIA Reflex")).Detail(LOCTEXT("LowLatencyDetail", "Less delay between mouse and screen"))
			.Value_Static(&FGraphicsSettings::GetLowLatencyText)
			.OnStep_Lambda([](int32 Direction) { FGraphicsSettings::SetLowLatency(FGraphicsSettings::StepLowLatency(UPlayerSettings::Get().GetLowLatency(), Direction)); }));
	}
	Rows.Append({
		Hdr,
		SNew(SMenuButton).Label(LOCTEXT("Display", "Display"))
			.Value_Lambda([Window]() { return Window->GetModeText(); })
			.OnStep_Lambda([Window](int32 Direction) { Window->StepMode(Direction); }),
		Resolution,
		Apply,
	});
	return Rows;
}

#undef LOCTEXT_NAMESPACE

// Copyright Epic Games, Inc. All Rights Reserved.

#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"
#include "Performance/MaxTickRateHandlerModule.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Settings/GraphicsSettings.h"
#include "Settings/PlayerSettings.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipePlayerSettingsTest, "SweepSnipe.Settings.Player", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipePlayerSettingsTest::RunTest(const FString& Parameters)
{
	UPlayerSettings& Settings = UPlayerSettings::Get();
	const float Sensitivity = Settings.GetSensitivity();
	const float Volume = Settings.GetVolume();
	const float Music = Settings.GetMusicVolume();
	const float Ambience = Settings.GetAmbienceVolume();
	const float Announcer = Settings.GetAnnouncerVolume();
	const bool bBinaural = Settings.IsBinaural();

	Settings.SetSensitivity(1.234f);
	TestEqual(TEXT("Rounded to a step"), Settings.GetSensitivity(), 1.25f, 0.0001f);
	Settings.SetSensitivity(-3.f);
	TestEqual(TEXT("The mouse always works"), Settings.GetSensitivity(), UPlayerSettings::MinSensitivity, 0.0001f);
	Settings.SetSensitivity(100.f);
	TestEqual(TEXT("Up to a limit"), Settings.GetSensitivity(), UPlayerSettings::MaxSensitivity, 0.0001f);
	Settings.SetVolume(2.f);
	TestEqual(TEXT("No louder than it is"), Settings.GetVolume(), 1.f);

	Settings.SetSensitivity(0.7f);
	Settings.SetVolume(0.f);
	Settings.SetMusicVolume(0.35f);
	Settings.SetAmbienceVolume(0.6f);
	Settings.SetAnnouncerVolume(0.45f);
	Settings.SetBinaural(true);
	Settings.SaveConfig();
	Settings.SetSensitivity(2.f);
	Settings.SetVolume(1.f);
	Settings.SetMusicVolume(1.f);
	Settings.SetAmbienceVolume(1.f);
	Settings.SetAnnouncerVolume(1.f);
	Settings.SetBinaural(false);
	Settings.ReloadConfig();
	TestEqual(TEXT("Sensitivity is saved"), Settings.GetSensitivity(), 0.7f, 0.0001f);
	TestEqual(TEXT("So is silence"), Settings.GetVolume(), 0.f);
	TestEqual(TEXT("And the music's volume"), Settings.GetMusicVolume(), 0.35f, 0.0001f);
	TestEqual(TEXT("And the ambience's"), Settings.GetAmbienceVolume(), 0.6f, 0.0001f);
	TestEqual(TEXT("And the announcer's"), Settings.GetAnnouncerVolume(), 0.45f, 0.0001f);
	TestTrue(TEXT("And binaural sound"), Settings.IsBinaural());

	const IConsoleVariable* Disable = IConsoleManager::Get().FindConsoleVariable(TEXT("au.DisableBinauralSpatialization"));
	if (TestNotNull(TEXT("The engine's switch for it"), Disable))
	{
		Settings.SetBinaural(true);
		TestEqual(TEXT("On at once"), Disable->GetInt(), 0);
		Settings.SetBinaural(false);
		TestEqual(TEXT("And off"), Disable->GetInt(), 1);
	}
	Settings.SetSensitivity(Sensitivity);
	Settings.SetVolume(Volume);
	Settings.SetMusicVolume(Music);
	Settings.SetAmbienceVolume(Ambience);
	Settings.SetAnnouncerVolume(Announcer);
	Settings.SetBinaural(bBinaural);
	Settings.SaveConfig();
	return true;
}

namespace
{
	/** Stands in for the Reflex plugin, which needs an NVIDIA card. */
	struct FFakeTickRateHandler : IMaxTickRateHandlerModule
	{
		bool bEnabled = false;
		uint32 Flags = 0;

		virtual void Initialize() override {}
		virtual void SetEnabled(bool bInEnabled) override { bEnabled = bInEnabled; }
		virtual bool GetEnabled() override { return bEnabled; }
		virtual bool GetAvailable() override { return true; }
		virtual void SetFlags(uint32 InFlags) override { Flags = InFlags; }
		virtual uint32 GetFlags() override { return Flags; }
		virtual bool HandleMaxTickRate(float) override { return false; }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeLowLatencyTest, "SweepSnipe.Settings.LowLatency", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeLowLatencyTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("Up"), FGraphicsSettings::StepLowLatency(ELowLatency::Off, 1) == ELowLatency::On);
	TestTrue(TEXT("Round from the top"), FGraphicsSettings::StepLowLatency(ELowLatency::Boost, 1) == ELowLatency::Off);
	TestTrue(TEXT("And from the bottom"), FGraphicsSettings::StepLowLatency(ELowLatency::Off, -1) == ELowLatency::Boost);

	UPlayerSettings& Settings = UPlayerSettings::Get();
	const ELowLatency Before = Settings.GetLowLatency();
	FFakeTickRateHandler Handler;
	IModularFeatures::Get().RegisterModularFeature(IMaxTickRateHandlerModule::GetModularFeatureName(), &Handler);
	TestTrue(TEXT("It's there with a card that has it"), FGraphicsSettings::HasLowLatency());
	FGraphicsSettings::SetLowLatency(ELowLatency::On);
	TestTrue(TEXT("On"), Handler.bEnabled && Handler.Flags == 1);
	FGraphicsSettings::SetLowLatency(ELowLatency::Boost);
	TestTrue(TEXT("With boost"), Handler.bEnabled && Handler.Flags == 3);
	FGraphicsSettings::SetLowLatency(ELowLatency::Off);
	TestFalse(TEXT("Off"), Handler.bEnabled);
	Settings.SetLowLatency(ELowLatency::On);
	Settings.ReloadConfig();
	TestTrue(TEXT("The choice is saved"), Settings.GetLowLatency() == ELowLatency::Off);

	FGraphicsSettings::SetLowLatency(Before);
	IModularFeatures::Get().UnregisterModularFeature(IMaxTickRateHandlerModule::GetModularFeatureName(), &Handler);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeHdrTest, "SweepSnipe.Settings.Hdr", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeHdrTest::RunTest(const FString& Parameters)
{
	// Tests run in the editor, which never has it, whatever the screen.
	const IConsoleVariable* Allowed = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AllowHDR"));
	TestTrue(TEXT("The game allows it"), Allowed && Allowed->GetBool());
	TestFalse(TEXT("The editor doesn't have it"), FGraphicsSettings::HasHdr());
	FGraphicsSettings::SetHdr(true);
	TestFalse(TEXT("So it can't be turned on"), FGraphicsSettings::IsHdrOn());
	TestFalse(TEXT("And isn't kept"), UGameUserSettings::GetGameUserSettings()->IsHDREnabled());
	TestFalse(TEXT("It says so"), FGraphicsSettings::GetHdrText().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeGraphicsStepsTest, "SweepSnipe.Settings.GraphicsSteps", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeGraphicsStepsTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Quality goes up"), FGraphicsSettings::StepQuality(1, 1), 2);
	TestEqual(TEXT("Round from the top"), FGraphicsSettings::StepQuality(3, 1), 0);
	TestEqual(TEXT("And from the bottom"), FGraphicsSettings::StepQuality(0, -1), 3);
	TestEqual(TEXT("From a mix to the best"), FGraphicsSettings::StepQuality({}, 1), 3);

	TestEqual(TEXT("From no limit to the lowest"), FGraphicsSettings::StepFrameRateLimit(0.f, 1), 60.f);
	TestEqual(TEXT("Or the highest"), FGraphicsSettings::StepFrameRateLimit(0.f, -1), 360.f);
	TestEqual(TEXT("And off again"), FGraphicsSettings::StepFrameRateLimit(60.f, -1), 0.f);
	TestEqual(TEXT("From one of the file's own"), FGraphicsSettings::StepFrameRateLimit(100.f, 1), 120.f);

	const TArray<FIntPoint> Choices = { { 1280, 720 }, { 1920, 1080 }, { 2560, 1440 } };
	auto Step = [&Choices](FIntPoint Current, int32 Direction) { return FGraphicsSettings::StepResolution(Choices, Current, Direction); };
	TestEqual(TEXT("The next size"), Step({ 1280, 720 }, 1), FIntPoint(1920, 1080));
	TestEqual(TEXT("The one before"), Step({ 1920, 1080 }, -1), FIntPoint(1280, 720));
	TestEqual(TEXT("Round"), Step({ 2560, 1440 }, 1), FIntPoint(1280, 720));
	TestEqual(TEXT("Up from in between"), Step({ 1600, 900 }, 1), FIntPoint(1920, 1080));
	TestEqual(TEXT("Down from in between"), Step({ 1600, 900 }, -1), FIntPoint(1280, 720));
	TestEqual(TEXT("Down from beyond"), Step({ 3840, 2160 }, -1), FIntPoint(2560, 1440));
	TestEqual(TEXT("No choices, no change"), FGraphicsSettings::StepResolution({}, { 800, 600 }, 1), FIntPoint(800, 600));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeGraphicsPixelsTest, "SweepSnipe.Settings.GraphicsPixels", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeGraphicsPixelsTest::RunTest(const FString& Parameters)
{
	for (const FIntPoint Size : { FIntPoint(1280, 720), FIntPoint(1920, 1080), FIntPoint(2560, 1440), FIntPoint(3440, 1440), FIntPoint(3840, 2160) })
	{
		float Last = 0.f;
		for (int32 Quality = 0; Quality < FGraphicsSettings::NumQualities; ++Quality)
		{
			const float Percentage = FGraphicsSettings::GetScreenPercentage(Quality, Size);
			TestTrue(FString::Printf(TEXT("Quality %d draws more than the one below at %d x %d"), Quality, Size.X, Size.Y), Percentage > Last);
			Last = Percentage;
		}
	}
	TestEqual(TEXT("Ultra draws what the engine would at 1440p"), FGraphicsSettings::GetScreenPercentage(3, { 2560, 1440 }), 60.6f, 0.1f);
	TestEqual(TEXT("And at 4K"), FGraphicsSettings::GetScreenPercentage(3, { 3840, 2160 }), 50.f, 0.1f);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

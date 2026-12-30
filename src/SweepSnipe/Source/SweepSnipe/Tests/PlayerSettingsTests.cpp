// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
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
	Settings.SaveConfig();
	Settings.SetSensitivity(2.f);
	Settings.SetVolume(1.f);
	Settings.SetMusicVolume(1.f);
	Settings.SetAmbienceVolume(1.f);
	Settings.SetAnnouncerVolume(1.f);
	Settings.ReloadConfig();
	TestEqual(TEXT("Sensitivity is saved"), Settings.GetSensitivity(), 0.7f, 0.0001f);
	TestEqual(TEXT("So is silence"), Settings.GetVolume(), 0.f);
	TestEqual(TEXT("And the music's volume"), Settings.GetMusicVolume(), 0.35f, 0.0001f);
	TestEqual(TEXT("And the ambience's"), Settings.GetAmbienceVolume(), 0.6f, 0.0001f);
	TestEqual(TEXT("And the announcer's"), Settings.GetAnnouncerVolume(), 0.45f, 0.0001f);

	Settings.SetSensitivity(Sensitivity);
	Settings.SetVolume(Volume);
	Settings.SetMusicVolume(Music);
	Settings.SetAmbienceVolume(Ambience);
	Settings.SetAnnouncerVolume(Announcer);
	Settings.SaveConfig();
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

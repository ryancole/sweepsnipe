// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Settings/SweepSnipeSettings.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundWave.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeShotDistanceTest, "SweepSnipe.Effects.ShotDistance", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeShotDistanceTest::RunTest(const FString& Parameters)
{
	for (const FSoftObjectPath& Path : USweepSnipeSettings::Get().FireSounds)
	{
		const USoundBase* Sound = Cast<USoundBase>(Path.TryLoad());
		const FSoundAttenuationSettings* Settings = Sound ? Sound->GetAttenuationSettingsToApply() : nullptr;
		if (!TestNotNull(*Path.GetAssetName(), Settings))
		{
			continue;
		}
		// How much quieter than right beside you, in dB.
		auto Quieter = [Settings](float Metres)
		{
			return -20.f * FMath::LogX(10.f, FMath::Max(Settings->Evaluate(FTransform::Identity, FVector(Metres * 100.0, 0.0, 0.0)), 1e-5f));
		};
		AddInfo(FString::Printf(TEXT("%s: 10 m %.1f, 30 m %.1f, 60 m %.1f, 110 m %.1f, 175 m %.1f dB quieter"), *Path.GetAssetName(), Quieter(10.f), Quieter(30.f), Quieter(60.f), Quieter(110.f), Quieter(175.f)));
		TestTrue(TEXT("Full volume close up"), Quieter(5.f) < 0.5f);
		TestTrue(TEXT("Across the middle of a map is plainly further off"), Quieter(60.f) > 5.f);
		TestTrue(TEXT("The far end of Drydock (110 m) further still"), Quieter(110.f) > Quieter(60.f) + 4.f);
		TestTrue(TEXT("The far end of Farfield (175 m) can still be heard"), Quieter(175.f) < 24.f);
		TestTrue(TEXT("Distance dulls it"), Settings->bAttenuateWithLPF && Settings->LPFFrequencyAtMax < 5000.f && Settings->LPFRadiusMax > 11000.f);
		TestTrue(TEXT("It comes from somewhere"), bool(Settings->bSpatialize));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeMenuMusicTest, "SweepSnipe.Audio.MenuMusic", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeMenuMusicTest::RunTest(const FString& Parameters)
{
	const USoundWave* Music = Cast<USoundWave>(USweepSnipeSettings::Get().MenuMusic.TryLoad());
	if (TestNotNull(TEXT("The menu's music"), Music))
	{
		TestTrue(TEXT("It loops"), bool(Music->bLooping));
		TestEqual(TEXT("It's in stereo"), Music->NumChannels, 2);
		TestTrue(TEXT("It takes minutes to come round"), Music->Duration > 120.f);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

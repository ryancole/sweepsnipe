// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/MatchMusicSubsystem.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeAmbienceTest, "SweepSnipe.Audio.Ambience", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeAmbienceTest::RunTest(const FString& Parameters)
{
	auto Load = [this](const FSoftObjectPath& Path)
	{
		const USoundWave* Wave = Cast<USoundWave>(Path.TryLoad());
		TestNotNull(*Path.GetAssetName(), Wave);
		return Wave;
	};
	for (const FPlayableMap& Map : USweepSnipeSettings::Get().Maps)
	{
		const FString Name = Map.Map.GetAssetName();
		if (const USoundWave* Bed = Load(Map.AmbienceBed))
		{
			TestTrue(*(Name + TEXT("'s bed loops")), bool(Bed->bLooping));
			TestEqual(*(Name + TEXT("'s bed is in stereo")), Bed->NumChannels, 2);
			TestTrue(*(Name + TEXT("'s bed takes most of a minute to come round")), Bed->Duration > 45.f);
		}
		TestFalse(*(Name + TEXT(" has sounds of its own places")), Map.Ambience.IsEmpty());
		for (const FAmbientSource& Source : Map.Ambience)
		{
			TestFalse(*(Name + TEXT(": a source is somewhere")), Source.Places.IsEmpty());
			TestTrue(*(Name + TEXT(": the waits are in order")), Source.MinWaitSeconds <= Source.MaxWaitSeconds);
			for (const FSoftObjectPath& Path : Source.Sounds)
			{
				if (const USoundWave* Sound = Load(Path))
				{
					const FString Which = Path.GetAssetName();
					TestEqual(*(Which + TEXT(" loops if it never stops")), bool(Sound->bLooping), Source.IsLoop());
					TestEqual(*(Which + TEXT(" is in mono, to come from somewhere")), Sound->NumChannels, 1);
					const FSoundAttenuationSettings* Attenuation = Sound->GetAttenuationSettingsToApply();
					TestTrue(*(Which + TEXT(" fades with distance")), Attenuation && Attenuation->bAttenuate && Attenuation->bSpatialize);
					TestTrue(*(Which + TEXT(" comes back in range")), !Source.IsLoop() || Sound->VirtualizationMode != EVirtualizationMode::Disabled);
				}
			}
			// The maps match themselves turned half round, and so must the noise that's always there, or one end hides footsteps better.
			for (const FVector& Place : Source.IsLoop() ? Source.Places : TArray<FVector>())
			{
				TestTrue(*(Name + TEXT(": both ends get the same")), Source.Places.ContainsByPredicate([&Place](const FVector& Other) { return Other.Equals(FVector(-Place.X, -Place.Y, Place.Z), 1.0); }));
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeMatchCuesTest, "SweepSnipe.Audio.MatchCues", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeMatchCuesTest::RunTest(const FString& Parameters)
{
	using namespace SweepSnipe;
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	for (const FSoftObjectPath& Path : { Settings.CountdownCue, Settings.MatchPointCue, Settings.VictoryCue, Settings.DefeatCue })
	{
		const USoundWave* Cue = Cast<USoundWave>(Path.TryLoad());
		if (TestNotNull(*Path.GetAssetName(), Cue))
		{
			TestFalse(TEXT("It plays once"), bool(Cue->bLooping));
			TestEqual(TEXT("It's in stereo"), Cue->NumChannels, 2);
		}
	}

	FMatchCues Cues;
	FMatchMoment Now;
	Now.KillsToWin = 3;
	Now.MySlot = 1;
	auto Is = [&](const TCHAR* What, EMatchCue Expected) { TestTrue(What, Cues.Update(Now, 3.f) == Expected); };
	Is(TEXT("Nothing in the lobby"), EMatchCue::None);
	Now.Phase = EDuelPhase::Countdown;
	Now.TimeLeft = 5.f;
	Is(TEXT("A long countdown waits"), EMatchCue::None);
	Now.TimeLeft = 2.98f;
	Is(TEXT("The countdown"), EMatchCue::Countdown);
	Is(TEXT("Once"), EMatchCue::None);
	Now.Phase = EDuelPhase::Playing;
	Is(TEXT("Nothing as play starts"), EMatchCue::None);
	Now.MostKills = 1;
	Is(TEXT("Nor at a kill"), EMatchCue::None);
	Now.MostKills = 2;
	Is(TEXT("Match point, whoever has it"), EMatchCue::MatchPoint);
	Is(TEXT("Once too, also when the other gets there"), EMatchCue::None);
	Now.MostKills = 3;
	Is(TEXT("The winning kill can arrive before the result"), EMatchCue::None);
	Now.Phase = EDuelPhase::MatchOver;
	Is(TEXT("Not before the winner is known"), EMatchCue::None);
	Now.Winner = 0;
	Is(TEXT("Lost"), EMatchCue::Defeat);
	Is(TEXT("Once as well"), EMatchCue::None);

	Now = FMatchMoment();
	Cues.Update(Now, 3.f);
	Now.KillsToWin = 1;
	Now.MySlot = 1;
	Now.Phase = EDuelPhase::Countdown;
	Now.TimeLeft = 1.f;
	Is(TEXT("Too late to join the countdown"), EMatchCue::None);
	Now.Phase = EDuelPhase::Playing;
	Is(TEXT("No match point in a duel to 1"), EMatchCue::None);
	Now.Phase = EDuelPhase::MatchOver;
	Now.Winner = 1;
	Is(TEXT("Won"), EMatchCue::Victory);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

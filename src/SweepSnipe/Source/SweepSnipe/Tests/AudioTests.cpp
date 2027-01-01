// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/ReverbSubsystem.h"
#include "Effects/ShotAudio.h"
#include "Game/MatchMusicSubsystem.h"
#include "Misc/AutomationTest.h"
#include "Settings/SweepSnipeSettings.h"
#include "Sound/ReverbEffect.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundConcurrency.h"
#include "Player/PlayerVoiceComponent.h"
#include "Sound/SoundWave.h"
#include "Tests/TestWorld.h"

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeSoundVariationsTest, "SweepSnipe.Audio.Variations", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeSoundVariationsTest::RunTest(const FString& Parameters)
{
	int32 Place = 0;
	TestTrue(TEXT("Nothing to play"), ShotAudio::NextVariation({}, Place).IsNull());

	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	for (const TArray<FSoftObjectPath>* Variations : { &Settings.FireSounds, &Settings.CycleSounds, &Settings.WorldImpactSounds, &Settings.ShieldHitSounds, &Settings.DeathCrySounds, &Settings.FallScreamSounds })
	{
		if (!TestTrue(TEXT("More than one"), Variations->Num() > 1))
		{
			continue;
		}
		Place = 0;
		TSet<FSoftObjectPath> Heard;
		for (int32 Index = 0; Index < Variations->Num(); ++Index)
		{
			const FSoftObjectPath Path = ShotAudio::NextVariation(*Variations, Place);
			TestNotNull(*Path.GetAssetName(), Cast<USoundWave>(Path.TryLoad()));
			Heard.Add(Path);
		}
		TestEqual(TEXT("Each is heard before any comes round again"), Heard.Num(), Variations->Num());
		TestEqual(TEXT("Then from the first"), ShotAudio::NextVariation(*Variations, Place), (*Variations)[0]);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeDeathCriesTest, "SweepSnipe.Audio.DeathCries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeDeathCriesTest::RunTest(const FString& Parameters)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	auto Check = [this](TConstArrayView<FSoftObjectPath> Paths, float Shortest, float Longest)
	{
		for (const FSoftObjectPath& Path : Paths)
		{
			const FString Name = Path.GetAssetName();
			const USoundWave* Cry = Cast<USoundWave>(Path.TryLoad());
			if (!TestNotNull(*Name, Cry))
			{
				continue;
			}
			TestFalse(*(Name + TEXT(" plays once")), bool(Cry->bLooping));
			TestEqual(*(Name + TEXT(" is in mono, to come from somewhere")), Cry->NumChannels, 1);
			TestTrue(*FString::Printf(TEXT("%s is as long as it should be (%.2f s)"), *Name, Cry->Duration), Cry->Duration >= Shortest && Cry->Duration <= Longest);
			const FSoundAttenuationSettings* Attenuation = Cry->GetAttenuationSettingsToApply();
			TestTrue(*(Name + TEXT(" fades with distance")), Attenuation && Attenuation->bAttenuate && Attenuation->bSpatialize);
		}
	};
	Check(Settings.DeathCrySounds, 0.2f, 1.3f);
	Check(Settings.FallScreamSounds, 1.2f, 3.6f);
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

	auto SecondsOf = [](const FSoftObjectPath& Path)
	{
		const USoundWave* Cue = Cast<USoundWave>(Path.TryLoad());
		return Cue ? Cue->Duration : 0.f;
	};
	TestTrue(TEXT("The game mode is said after play starts, before the music ends"),
		Settings.CountdownLineSeconds > Settings.CountdownCueLeadSeconds && Settings.CountdownLineSeconds < SecondsOf(Settings.CountdownCue));
	TestTrue(TEXT("Match point is said in the second half of its music"),
		Settings.MatchPointLineSeconds > 0.5f * SecondsOf(Settings.MatchPointCue) && Settings.MatchPointLineSeconds < SecondsOf(Settings.MatchPointCue));

	FMatchCues Cues;
	FMatchMoment Now;
	Now.KillsToWin = 3;
	Now.MyTeam = 1;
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
	Now.MyTeam = 1;
	Now.Phase = EDuelPhase::Countdown;
	Now.TimeLeft = 1.f;
	Is(TEXT("Too late to join the countdown"), EMatchCue::None);
	Now.Phase = EDuelPhase::Playing;
	Is(TEXT("No match point in a duel to 1"), EMatchCue::None);
	Now.Phase = EDuelPhase::MatchOver;
	Now.Winner = 1;
	Is(TEXT("Won"), EMatchCue::Victory);

	Now = FMatchMoment();
	Now.KillsToWin = 3;
	Now.MyTeam = 1;
	Now.Phase = EDuelPhase::Playing;
	Now.MostKills = 2;
	Cues.Jump();
	Is(TEXT("A replay that jumps past match point leaves it out"), EMatchCue::None);
	Is(TEXT("Also later"), EMatchCue::None);
	Cues.Jump();
	Now.MostKills = 1;
	Is(TEXT("Jumping back before it"), EMatchCue::None);
	Now.MostKills = 2;
	Is(TEXT("It comes again"), EMatchCue::MatchPoint);
	Now.Phase = EDuelPhase::MatchOver;
	Now.Winner = 1;
	Cues.Jump();
	Is(TEXT("Nor the result, if it's past"), EMatchCue::None);
	Now.Phase = EDuelPhase::Countdown;
	Now.TimeLeft = 2.5f;
	Cues.Jump();
	Is(TEXT("A countdown can be joined"), EMatchCue::Countdown);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeAnnouncerLinesTest, "SweepSnipe.Audio.AnnouncerLines", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeAnnouncerLinesTest::RunTest(const FString& Parameters)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	float LastPriority = 0.f;
	for (const EAnnouncement What : TEnumRange<EAnnouncement>())
	{
		const FAnnouncerLines* Lines = Settings.AnnouncerLines.Find(What);
		if (!TestTrue(*(UEnum::GetValueAsString(What) + TEXT(" has more than one line")), Lines && Lines->Sounds.Num() > 1))
		{
			continue;
		}
		float Priority = 0.f;
		for (const FSoftObjectPath& Path : Lines->Sounds)
		{
			const USoundWave* Line = Cast<USoundWave>(Path.TryLoad());
			const FString Name = Path.GetAssetName();
			if (!TestNotNull(*Name, Line))
			{
				continue;
			}
			TestFalse(*(Name + TEXT(" plays once")), bool(Line->bLooping));
			TestTrue(*(Name + TEXT(" is short")), Line->Duration <= 1.5f);
			TestEqual(*(Name + TEXT(" is in stereo, as the engine halves mono")), Line->NumChannels, 2);
			TestTrue(*(Name + TEXT(" is heard alone")), Line->ConcurrencySet.Num() == 1);
			for (const USoundConcurrency* Concurrency : Line->ConcurrencySet)
			{
				TestTrue(TEXT("One line at a time"), Concurrency && Concurrency->Concurrency.GetMaxCount() == 1);
				TestTrue(TEXT("The most special"), Concurrency && Concurrency->Concurrency.ResolutionRule == EMaxConcurrentResolutionRule::StopLowestPriorityThenPreventNew);
			}
			TestNotNull(*(Name + TEXT(" has a class, which turns the music down")), Line->GetSoundClass());
			TestTrue(*(Name + TEXT(" comes before less special ones")), Line->Priority > LastPriority);
			Priority = Line->Priority;
		}
		LastPriority = Priority;
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeWallsTest, "SweepSnipe.Audio.Walls", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeWallsTest::RunTest(const FString& Parameters)
{
	// Every sound from a place is muffled, and all alike.
	const FSoundAttenuationSettings Voice = SweepSnipe::Voice::MakeAttenuation(false);
	for (const TCHAR* Name : { TEXT("SA_Report"), TEXT("SA_Impact"), TEXT("SA_Casing"), TEXT("SA_Footstep"), TEXT("SA_AmbienceNear"), TEXT("SA_AmbienceFar") })
	{
		const USoundAttenuation* Asset = LoadObject<USoundAttenuation>(nullptr, *FString::Printf(TEXT("/Game/SweepSnipe/Audio/%s.%s"), Name, Name));
		if (!TestNotNull(Name, Asset))
		{
			continue;
		}
		const FSoundAttenuationSettings& Settings = Asset->Attenuation;
		TestTrue(*FString::Printf(TEXT("%s: walls muffle it"), Name), bool(Settings.bEnableOcclusion));
		TestTrue(*FString::Printf(TEXT("%s: only what hides someone does"), Name), Settings.OcclusionTraceChannel == ECC_Visibility);
		TestEqual(*FString::Printf(TEXT("%s: as dull as a voice"), Name), Settings.OcclusionLowPassFilterFrequency, Voice.OcclusionLowPassFilterFrequency);
		TestEqual(*FString::Printf(TEXT("%s: as quiet as a voice"), Name), Settings.OcclusionVolumeAttenuation, Voice.OcclusionVolumeAttenuation);
	}

	// What the engine finds from where a sound is played. The floor is at 0, and the wall from 500 to 520.
	SweepSnipeTests::FTestWorld World;
	World.Box(FVector(510.0, 0.0, 200.0), FVector(0.2, 20.0, 4.0));
	const FVector Listener(0.0, 0.0, 160.0);
	auto IsMuffled = [&World, &Listener](const FVector& Location)
	{
		return World.World->LineTraceTestByChannel(ShotAudio::ClearOfSurface(*World.World, Location, Listener), Listener, ECC_Visibility);
	};
	TestFalse(TEXT("In the open"), IsMuffled(FVector(300.0, 0.0, 100.0)));
	TestTrue(TEXT("Behind the wall"), IsMuffled(FVector(800.0, 0.0, 100.0)));
	TestFalse(TEXT("A bullet hitting the near side"), IsMuffled(FVector(500.0, 50.0, 120.0)));
	TestTrue(TEXT("A bullet hitting the far side"), IsMuffled(FVector(520.0, 50.0, 120.0)));
	TestFalse(TEXT("On the ground, nearby"), IsMuffled(FVector(200.0, 100.0, 0.0)));
	TestFalse(TEXT("On the ground, far off"), IsMuffled(FVector(-4000.0, 0.0, 0.0)));
	TestTrue(TEXT("On the ground behind the wall"), IsMuffled(FVector(900.0, 0.0, 0.0)));
	TestEqual(TEXT("At your ear, where it is"), ShotAudio::ClearOfSurface(*World.World, Listener, Listener), Listener);

	World.Dummy(FVector(-300.0, 0.0, 0.0));
	TestFalse(TEXT("Players muffle nothing"), IsMuffled(FVector(-600.0, 0.0, 120.0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeReverbTest, "SweepSnipe.Audio.Reverb", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeReverbTest::RunTest(const FString& Parameters)
{
	for (const FPlayableMap& Map : USweepSnipeSettings::Get().Maps)
	{
		const UReverbEffect* Effect = UReverbSubsystem::MakeEffect(GetTransientPackage(), Map.Reverb);
		const FString Name = Map.Map.GetAssetName();
		TestTrue(*(Name + TEXT(" has a reverb")), Effect->Gain > 0.f && Effect->ReflectionsGain > 0.f);
		TestTrue(*(Name + TEXT("'s is within what the engine takes")), Effect->Gain <= 1.f && Effect->ReflectionsGain <= 3.16f && Effect->ReflectionsDelay <= 0.3f
			&& Effect->LateDelay <= 0.1f && Effect->DecayTime >= 0.1f && Effect->DecayTime <= 20.f);
	}

	auto SendOf = [this](const TCHAR* Name)
	{
		const USoundAttenuation* Asset = LoadObject<USoundAttenuation>(nullptr, *FString::Printf(TEXT("/Game/SweepSnipe/Audio/%s.%s"), Name, Name));
		const bool bSet = Asset && Asset->Attenuation.bEnableReverbSend && Asset->Attenuation.ReverbSendMethod == EReverbSendMethod::Manual;
		TestTrue(*FString::Printf(TEXT("%s says how much"), Name), bSet);
		return bSet ? Asset->Attenuation.ManualReverbSendLevel : -1.f;
	};
	const float Report = SendOf(TEXT("SA_Report"));
	const float Footstep = SendOf(TEXT("SA_Footstep"));
	TestTrue(TEXT("Shots ring out"), Report > SendOf(TEXT("SA_Impact")));
	TestTrue(TEXT("Footsteps hardly do"), Footstep > 0.f && Footstep < 0.3f);
	TestEqual(TEXT("Ambience has its own"), SendOf(TEXT("SA_AmbienceNear")) + SendOf(TEXT("SA_AmbienceFar")), 0.f);
	const USoundClass* Gunfire = LoadObject<USoundClass>(nullptr, TEXT("/Game/SweepSnipe/Audio/SCL_Gunfire.SCL_Gunfire"));
	TestTrue(TEXT("A player's own shots ring out as others' do"), Gunfire && Gunfire->Properties.Default2DReverbSendAmount == Report);
	for (const FSoftObjectPath& Path : USweepSnipeSettings::Get().FireSounds)
	{
		const USoundBase* Sound = Cast<USoundBase>(Path.TryLoad());
		TestTrue(*(Path.GetAssetName() + TEXT(" is gunfire")), Sound && Sound->GetSoundClass() == Gunfire);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

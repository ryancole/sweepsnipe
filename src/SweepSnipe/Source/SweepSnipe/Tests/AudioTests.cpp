// Copyright Epic Games, Inc. All Rights Reserved.

#include "AudioPluginUtilities.h"
#include "Effects/ReverbSubsystem.h"
#include "Effects/ShotAudio.h"
#include "Effects/Surface.h"
#include "Game/MatchMusicSubsystem.h"
#include "IAudioExtensionPlugin.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Settings/SweepSnipeSettings.h"
#include "Sound/ReverbEffect.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundConcurrency.h"
#include "Sound/SoundGenerator.h"
#include "Player/PlayerVoiceComponent.h"
#include "Sound/SoundWave.h"
#include "Tests/TestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	/** What a MetaSound plays, without a sound device: interleaved, at 48 kHz. Empty if it can't be made. */
	TArray<float> RenderMetaSound(USoundWave& Sound, int32 NumChannels, uint64 Instance)
	{
		constexpr int32 SampleRate = 48000;
		constexpr int32 BlockFrames = 480;
		FSoundGeneratorInitParams Params;
		Params.SampleRate = SampleRate;
		Params.AudioMixerNumOutputFrames = BlockFrames;
		Params.NumChannels = 2;
		Params.NumFramesPerCallback = BlockFrames;
		Params.InstanceID = Instance;
		Params.GraphName = Sound.GetPathName();
		Params.RenderMode = Audio::EDeviceRenderMode::Deterministic; // From the first block on.
		TArray<float> Samples;
		if (const ISoundGeneratorPtr Generator = Sound.CreateSoundGenerator(Params, {}))
		{
			while (!Generator->IsFinished() && Samples.Num() < 8 * SampleRate * NumChannels)
			{
				const int32 At = Samples.AddZeroed(BlockFrames * NumChannels);
				Generator->GetNextBuffer(&Samples[At], BlockFrames * NumChannels);
			}
		}
		return Samples;
	}

	void SaveRendered(const TArray<float>& Samples, int32 NumChannels, const FString& Name)
	{
		TArray<int16> Pcm;
		for (const float Sample : Samples)
		{
			Pcm.Add(int16(FMath::Clamp(Sample, -1.f, 1.f) * 32767.f));
		}
		TArray<uint8> File;
		SerializeWaveFile(File, reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * sizeof(int16), NumChannels, 48000);
		FFileHelper::SaveArrayToFile(File, *(FPaths::ProjectSavedDir() / Name));
	}
}

/** An effect that's streamed isn't in memory when it's first played, and the packaged game logs an error for it: see ShotAudio::PrepareWaves. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeEffectsInMemoryTest, "SweepSnipe.Effects.SoundsInMemory", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeEffectsInMemoryTest::RunTest(const FString& Parameters)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	for (const FSoftObjectPath* Path : { &Settings.VentSound, &Settings.CasingBounceSound, &Settings.ZoomInSound, &Settings.MeleeHitSound, &Settings.GrenadeExplosionSound,
		&Settings.RocketExplosionSound, &Settings.LobbyJoinSound })
	{
		const USoundWave* Wave = Cast<USoundWave>(Path->TryLoad());
		if (TestNotNull(Path->ToString(), Wave) && !Wave->bProcedural)
		{
			TestEqual(Path->ToString(), Wave->LoadingBehavior, ESoundWaveLoadingBehavior::ForceInline);
		}
	}
	return true;
}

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
	for (const TArray<FSoftObjectPath>* Variations : { &Settings.FireSounds, &Settings.CycleSounds, &Settings.ShieldHitSounds, &Settings.DeathCrySounds, &Settings.FallScreamSounds })
	{
		const USoundWave* First = Variations->IsEmpty() ? nullptr : Cast<USoundWave>((*Variations)[0].TryLoad());
		if (First && First->bProcedural)
		{
			continue; // A MetaSound varies by itself.
		}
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeBinauralTest, "SweepSnipe.Audio.Binaural", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeBinauralTest::RunTest(const FString& Parameters)
{
	// Every sound from a place asks for it, and the player's own don't.
	for (const TCHAR* Name : { TEXT("SA_Report"), TEXT("SA_Impact"), TEXT("SA_Casing"), TEXT("SA_Footstep"), TEXT("SA_AmbienceNear"), TEXT("SA_AmbienceFar") })
	{
		const USoundAttenuation* Asset = LoadObject<USoundAttenuation>(nullptr, *FString::Printf(TEXT("/Game/SweepSnipe/Audio/%s.%s"), Name, Name));
		TestTrue(*FString::Printf(TEXT("%s is binaural for those who want it"), Name), Asset && Asset->Attenuation.SpatializationAlgorithm == SPATIALIZATION_HRTF);
	}
	SweepSnipeTests::FTestWorld World;
	UShotAudioSubsystem* Audio = World.World->GetSubsystem<UShotAudioSubsystem>();
	const USoundBase* Step = Cast<USoundBase>(SweepSnipe::GetFootsteps(ESurface::Stone)[0].TryLoad());
	if (TestNotNull(TEXT("The sounds' subsystem"), Audio) && TestNotNull(TEXT("A footstep"), Step))
	{
		const USoundAttenuation* Own = Audio->GetPanned(*Step);
		TestTrue(TEXT("One's own steps never are"), Own && Own->Attenuation.SpatializationAlgorithm == SPATIALIZATION_Default);
		TestTrue(TEXT("They fade as others' do"), Own && Own->Attenuation.FalloffDistance == Step->AttenuationSettings->Attenuation.FalloffDistance);
		TestTrue(TEXT("Made once"), Audio->GetPanned(*Step) == Own);
	}

#if PLATFORM_WINDOWS
	IAudioSpatializationFactory* Factory = AudioPluginUtilities::GetDesiredSpatializationPlugin();
	if (!TestNotNull(TEXT("The plugin"), Factory))
	{
		return false;
	}
	TestFalse(TEXT("It goes through the mix, and so to the reverb"), Factory->IsExternalSend());
	const TAudioSpatializationPtr Plugin = Factory->CreateNewSpatializationPlugin(nullptr);
	constexpr int32 NumFrames = 1024;
	FAudioPluginInitializationParams Params;
	Params.NumSources = 2;
	Params.NumOutputChannels = 2;
	Params.SampleRate = 48000;
	Params.BufferLength = NumFrames;
	Plugin->Initialize(Params);
	if (!TestTrue(TEXT("It starts"), Plugin->IsSpatializationEffectInitialized()))
	{
		return false;
	}

	struct FHeard
	{
		double Left = 0.0;
		double Right = 0.0;
		/** How much of it is high: the energy of its slope against its own. */
		double Brightness = 0.0;
		/** How much of it is round 7.5 kHz, where the outer ear dulls what comes from below. */
		double Band = 0.0;
		float Peak = 0.f;
		double Total() const { return Left + Right; }
	};
	double Seconds = 0.0;
	constexpr int32 NumBlocks = 40;
	// The same noise each time. The engine gives the direction as up, right, back.
	auto Hear = [&](const FVector& Direction, float Loudness = 0.1f, int32 NumChannels = 1)
	{
		Plugin->OnInitSource(1, NAME_None, NumChannels, nullptr);
		FRandomStream Random(7);
		FSpatializationParams Where;
		Where.EmitterPosition = Direction;
		Audio::FAlignedFloatBuffer In;
		In.SetNumUninitialized(NumFrames * NumChannels);
		FAudioPluginSourceInputData Input{};
		Input.SourceId = 1;
		Input.AudioBuffer = &In;
		Input.NumChannels = NumChannels;
		Input.SpatializationParams = &Where;
		FHeard Heard;
		double Slope = 0.0;
		const double Turn = 2.0 * UE_DOUBLE_PI * 7500.0 / Params.SampleRate;
		const double Width = 0.5 * FMath::Sin(Turn);
		double Before[2][4] = {}; // For each ear, the last two samples in, and out of the filter.
		for (int32 Block = 0; Block < NumBlocks; ++Block)
		{
			for (int32 Index = 0; Index < In.Num(); ++Index)
			{
				In[Index] = Index % NumChannels ? In[Index - 1] : Random.FRandRange(-Loudness, Loudness) / NumChannels;
			}
			FAudioPluginSourceOutputData Output;
			Output.AudioBuffer.SetNumZeroed(2 * NumFrames);
			const double Start = FPlatformTime::Seconds();
			Plugin->ProcessAudio(Input, Output);
			Seconds += FPlatformTime::Seconds() - Start;
			for (int32 Index = 0; Index < 2 * NumFrames; ++Index)
			{
				(Index % 2 ? Heard.Right : Heard.Left) += FMath::Square(double(Output.AudioBuffer[Index]));
				const double Sample = Output.AudioBuffer[Index];
				double (&Last)[4] = Before[Index % 2];
				const double Filtered = (Width * (Sample - Last[1]) + 2.0 * FMath::Cos(Turn) * Last[2] - (1.0 - Width) * Last[3]) / (1.0 + Width);
				Last[1] = Last[0];
				Last[0] = Sample;
				Last[3] = Last[2];
				Last[2] = Filtered;
				Heard.Band += FMath::Square(Filtered);
				Heard.Peak = FMath::Max(Heard.Peak, FMath::Abs(Output.AudioBuffer[Index]));
				Slope += Index < 2 ? 0.0 : FMath::Square(double(Output.AudioBuffer[Index]) - Output.AudioBuffer[Index - 2]);
			}
		}
		Heard.Brightness = Slope / FMath::Max(Heard.Total(), 1e-9);
		Heard.Band /= FMath::Max(Heard.Total(), 1e-9);
		return Heard;
	};
	auto Decibels = [](double Ratio) { return 10.0 * FMath::LogX(10.0, Ratio); };
	const FHeard Ahead = Hear(FVector(0.0, 0.0, -1.0));
	const FHeard Behind = Hear(FVector(0.0, 0.0, 1.0));
	const FHeard Right = Hear(FVector(0.0, 1.0, 0.0));
	const FHeard Left = Hear(FVector(0.0, -1.0, 0.0));
	const FHeard Above = Hear(FVector(1.0, 0.0, 0.0));
	const FHeard Below = Hear(FVector(-1.0, 0.0, 0.0));
	AddInfo(FString::Printf(TEXT("Brightness: ahead %.3f, behind %.3f. Round 7.5 kHz: above %.3f, below %.3f. %.1f us for each sound and block of 21 ms"), Ahead.Brightness, Behind.Brightness, Above.Band,
		Below.Band, 1e6 * Seconds / (6 * NumBlocks)));
	TestTrue(TEXT("From the right, in the right ear"), Decibels(Right.Right / Right.Left) > 6.0);
	TestTrue(TEXT("From the left, in the left ear"), Decibels(Left.Left / Left.Right) > 6.0);
	TestTrue(TEXT("Behind is duller than ahead"), Behind.Brightness < 0.97 * Ahead.Brightness);
	TestTrue(TEXT("Below is duller than above, where ears tell height"), Below.Band < 0.5 * Above.Band);
	for (const FHeard& Heard : { Ahead, Behind, Right, Left, Above, Below })
	{
		// Against the noise itself. Panned, half of its power is left ahead, and all of it at the sides.
		const double Level = Decibels(Heard.Total() / (NumBlocks * NumFrames * 0.01 / 3.0));
		TestTrue(*FString::Printf(TEXT("About as loud as panned (%.1f dB)"), Level), Level > -4.0 && Level < 4.0);
	}
	// The rifle's reports are in stereo.
	const FHeard Stereo = Hear(FVector(0.0, 1.0, 0.0), 0.1f, 2);
	TestTrue(TEXT("A stereo sound comes from its place too"), Decibels(Stereo.Right / Stereo.Left) > 6.0 && FMath::IsNearlyEqual(Decibels(Stereo.Total() / Right.Total()), 0.0, 0.1));
	for (const TCHAR* Name : { TEXT("S_RifleReport1"), TEXT("S_LauncherFire"), TEXT("S_GrenadeExplosion"), TEXT("S_RocketExplosion") })
	{
		const USoundWave* Shot = LoadObject<USoundWave>(nullptr, *FString::Printf(TEXT("/Game/SweepSnipe/Audio/%s.%s"), Name, Name));
		TestTrue(*FString::Printf(TEXT("The plugin takes %s"), Name), Shot && Shot->NumChannels <= Factory->GetMaxSupportedChannels());
	}
	const float Blast = Hear(FVector(0.0, 1.0, 0.0), 1.f).Peak;
	TestTrue(*FString::Printf(TEXT("A blast beside one doesn't clip (%.2f)"), Blast), Blast > 0.8f && Blast <= 0.951f);
	const FHeard AtTheEar = Hear(FVector::ZeroVector);
	TestTrue(TEXT("At the listener, still heard"), AtTheEar.Total() > 0.5 * Ahead.Total());
#endif
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeFootstepsTest, "SweepSnipe.Audio.Footsteps", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeFootstepsTest::RunTest(const FString& Parameters)
{
	for (const ESurface Surface : { ESurface::Stone, ESurface::Metal, ESurface::Wood, ESurface::Earth })
	{
		// Made while it plays, and never the same twice. So play some, without a sound device.
		const FString Name = UEnum::GetDisplayValueAsText(Surface).ToString();
		USoundBase* Step = Cast<USoundBase>(SweepSnipe::GetFootsteps(Surface)[0].TryLoad());
		USoundWave* Made = Cast<USoundWave>(Step);
		if (!TestTrue(TEXT("A footstep that's made while it plays"), Made && Made->bProcedural))
		{
			return false;
		}
		Made->InitResources();
		constexpr int32 SampleRate = 48000;
		constexpr int32 BlockFrames = 480;
		constexpr int32 NumSteps = 48;

		TArray<double> Levels;
		TSet<uint32> Different;
		double Longest = 0.0;
		double Seconds = 0.0;
		for (int32 Index = 0; Index < NumSteps; ++Index)
		{
			const double Start = FPlatformTime::Seconds();
			const TArray<float> Samples = RenderMetaSound(*Made, 1, Index + 1);
			if (!TestFalse(TEXT("It can be made"), Samples.IsEmpty()))
			{
				return false;
			}
			Seconds += FPlatformTime::Seconds() - Start;
			Longest = FMath::Max(Longest, double(Samples.Num()) / SampleRate);
			Different.Add(FCrc::MemCrc32(Samples.GetData(), Samples.Num() * sizeof(float)));

			// How loud the loudest 40 ms are, which is what makes it heard.
			constexpr int32 Window = SampleRate / 25;
			double Loudest = 0.0;
			float Peak = 0.f;
			for (int32 From = 0; From + Window <= Samples.Num(); From += BlockFrames)
			{
				double Sum = 0.0;
				for (int32 At = From; At < From + Window; ++At)
				{
					Sum += FMath::Square(double(Samples[At]));
					Peak = FMath::Max(Peak, FMath::Abs(Samples[At]));
				}
				Loudest = FMath::Max(Loudest, Sum / Window);
			}
			TestTrue(TEXT("It doesn't clip"), Peak < 0.95f);
			Levels.Add(10.0 * FMath::LogX(10.0, FMath::Max(Loudest, 1e-12)));

			SaveRendered(Samples, 1, FString::Printf(TEXT("Footsteps/%s%02d.wav"), *Name, Index)); // For scripts/audio/check_footsteps.py.
		}
		double Average = 0.0;
		for (const double Level : Levels)
		{
			Average += Level / NumSteps;
		}
		const double Faintest = FMath::Min(Levels);
		const double Loudest = FMath::Max(Levels);
		AddInfo(FString::Printf(TEXT("%s: %.1f dB on average, from %.1f to %.1f. At most %.0f ms long. %.2f ms to build and make one"), *Name, Average, Faintest, Loudest, 1000.0 * Longest, 1000.0 * Seconds / NumSteps));
		TestEqual(TEXT("No two are the same"), Different.Num(), NumSteps);
		TestTrue(TEXT("None is faint enough to miss"), Faintest > Average - 2.0);
		TestTrue(TEXT("Nor stands out"), Loudest < Average + 2.0);
		TestTrue(TEXT("It's a step, and ends"), Longest > 0.05 && Longest < 0.25);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeVariedShotsTest, "SweepSnipe.Audio.VariedShots", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeVariedShotsTest::RunTest(const FString& Parameters)
{
	struct FVaried
	{
		const TCHAR* Name;
		FSoftObjectPath Path;
		int32 NumChannels;
		double MinSeconds;
		double MaxSeconds;
	};
	if (!FApp::CanEverRenderAudio())
	{
		AddWarning(TEXT("Not tried: with -nosound the engine can't play recordings. check.ps1 uses -DeterministicAudio, which is silent too."));
		return true;
	}
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	// A player's own shot is heard in both ears, so it's in stereo. A ricochet always comes from somewhere.
	for (const FVaried& Varied : { FVaried{ TEXT("Shot"), Settings.FireSounds[0], 2, 3.0, 3.8 }, FVaried{ TEXT("Ricochet"), Settings.RicochetSound, 1, 0.5, 1.2 },
		FVaried{ TEXT("Impact"), SweepSnipe::GetBulletImpact(ESurface::Stone).Sounds[0], 1, 0.25, 0.5 }, FVaried{ TEXT("MetalImpact"), SweepSnipe::GetBulletImpact(ESurface::Metal).Sounds[0], 1, 0.25, 0.5 },
		FVaried{ TEXT("WoodImpact"), SweepSnipe::GetBulletImpact(ESurface::Wood).Sounds[0], 1, 0.25, 0.5 }, FVaried{ TEXT("EarthImpact"), SweepSnipe::GetBulletImpact(ESurface::Earth).Sounds[0], 1, 0.25, 0.5 },
		 FVaried{ TEXT("Bolt"), Settings.CycleSounds[0], 1, 0.3, 0.45 },
		FVaried{ TEXT("NearMiss"), Settings.NearMissSound, 1, 0.3, 0.5 } })
	{
		USoundWave* Made = Cast<USoundWave>(Varied.Path.TryLoad());
		if (!TestTrue(*FString::Printf(TEXT("%s is made while it plays"), Varied.Name), Made && Made->bProcedural))
		{
			continue;
		}
		ShotAudio::PrepareWaves(*Made);
		Made->InitResources();
		constexpr int32 Num = 16;
		TSet<uint32> Different;
		double Latest = 0.0;
		for (int32 Index = 0; Index < Num; ++Index)
		{
			const TArray<float> Samples = RenderMetaSound(*Made, Varied.NumChannels, Index + 1);
			if (!TestFalse(*FString::Printf(TEXT("%s can be made"), Varied.Name), Samples.IsEmpty()))
			{
				break;
			}
			Different.Add(FCrc::MemCrc32(Samples.GetData(), Samples.Num() * sizeof(float)));
			float Peak = 0.f;
			for (const float Sample : Samples)
			{
				Peak = FMath::Max(Peak, FMath::Abs(Sample));
			}
			TestTrue(*FString::Printf(TEXT("%s doesn't clip (%.2f)"), Varied.Name, Peak), Peak < 0.97f && Peak > 0.4f);
			const int32 Onset = Samples.IndexOfByPredicate([Peak](float Sample) { return FMath::Abs(Sample) > 0.1f * Peak; });
			Latest = FMath::Max(Latest, double(Onset / Varied.NumChannels) / 48.0);
			const double Seconds = Samples.Num() / Varied.NumChannels / 48000.0;
			TestTrue(*FString::Printf(TEXT("%s lasts as long as the recorded ones (%.2f s)"), Varied.Name, Seconds), Seconds > Varied.MinSeconds && Seconds < Varied.MaxSeconds);
			SaveRendered(Samples, Varied.NumChannels, FString::Printf(TEXT("Shots/%s%02d.wav"), Varied.Name, Index)); // For scripts/audio/check_shots.py.
		}
		TestEqual(*FString::Printf(TEXT("No two are the same: %s"), Varied.Name), Different.Num(), Num);
		TestTrue(*FString::Printf(TEXT("%s is heard at once (%.1f ms)"), Varied.Name, Latest), Latest < 4.0);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

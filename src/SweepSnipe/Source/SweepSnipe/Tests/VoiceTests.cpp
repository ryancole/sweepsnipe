// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Online/VoiceChat.h"
#include "Player/PlayerVoiceComponent.h"
#include "Range/SweepSnipeDummy.h"
#include "Settings/SweepSnipeSettings.h"
#include "Sound/SoundAttenuation.h"
#include "Tests/TestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SweepSnipe;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeVoiceRangeTest, "SweepSnipe.Voice.Range", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeVoiceRangeTest::RunTest(const FString& Parameters)
{
	const float Range = USweepSnipeSettings::Get().VoiceRangeMetres * 100.f;
	SweepSnipeTests::FTestWorld World;
	const AActor* Listener = World.Dummy(FVector::ZeroVector);
	const AActor* Near = World.Dummy(FVector(Range * 0.9, 0.0, 0.0));
	const AActor* Far = World.Dummy(FVector(Range * 2.0, 0.0, 0.0));
	TestTrue(TEXT("Someone near is heard"), Voice::CanHear(false, Listener, Near));
	TestFalse(TEXT("Someone far away isn't"), Voice::CanHear(false, Listener, Far));
	TestFalse(TEXT("Nor someone without a pawn"), Voice::CanHear(false, Listener, nullptr));
	TestFalse(TEXT("Nor by someone without one"), Voice::CanHear(false, nullptr, Near));
	TestTrue(TEXT("Before and after a match, everyone is"), Voice::CanHear(true, Listener, Far) && Voice::CanHear(true, nullptr, nullptr));

	const FSoundAttenuationSettings Nearby = Voice::MakeAttenuation(false);
	auto Volume = [&Nearby](float Cm) { return Nearby.Evaluate(FTransform::Identity, FVector(Cm, 0.0, 0.0)); };
	TestEqual(TEXT("Full volume beside you"), Volume(100.f), 1.f, 0.01f);
	TestTrue(TEXT("Quieter further off"), Volume(Range * 0.5f) < 0.6f && Volume(Range * 0.5f) > Volume(Range * 0.9f));
	TestTrue(TEXT("Still there near the edge"), Volume(Range * 0.9f) > 0.01f);
	TestEqual(TEXT("Silent beyond it"), Volume(Range * 1.01f), 0.f, 0.001f);
	TestTrue(TEXT("It comes from the speaker"), bool(Nearby.bSpatialize));

	const FSoundAttenuationSettings Everywhere = Voice::MakeAttenuation(true);
	TestFalse(TEXT("The same everywhere before and after a match"), bool(Everywhere.bAttenuate) || bool(Everywhere.bSpatialize));
	TestTrue(TEXT("Binaural during a match only, for those who want it"), Nearby.SpatializationAlgorithm == SPATIALIZATION_HRTF && Everywhere.SpatializationAlgorithm == SPATIALIZATION_Default);
	TestTrue(TEXT("Walls muffle it during a match only"), bool(Nearby.bEnableOcclusion) && !Everywhere.bEnableOcclusion);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeVoiceModeTest, "SweepSnipe.Voice.Mode", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeVoiceModeTest::RunTest(const FString& Parameters)
{
	const EVoiceMode Before = UVoiceChatSettings::GetMode();
	for (const EVoiceMode Mode : { EVoiceMode::PushToTalk, EVoiceMode::Off, EVoiceMode::OpenMic })
	{
		UVoiceChatSettings::SetMode(Mode);
		GetMutableDefault<UVoiceChatSettings>()->ReloadConfig();
		TestTrue(TEXT("The choice is saved"), UVoiceChatSettings::GetMode() == Mode);
	}
	UVoiceChatSettings::SetMode(Before);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

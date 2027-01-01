// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/ReverbSubsystem.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Settings/SweepSnipeSettings.h"
#include "Sound/ReverbEffect.h"

namespace
{
	const FName ReverbTag(TEXT("SweepSnipeMap"));
	/** The longest the engine puts between the first echo and the rest (s). */
	constexpr float MaxLateDelay = 0.1f;
}

bool UReverbSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE) && !IsRunningDedicatedServer();
}

UReverbEffect* UReverbSubsystem::MakeEffect(UObject* Outer, const FMapReverb& Reverb)
{
	UReverbEffect* Made = NewObject<UReverbEffect>(Outer);
	Made->DecayTime = Reverb.Decay;
	Made->ReflectionsDelay = Reverb.EchoSeconds;
	Made->LateDelay = FMath::Min(Reverb.EchoSeconds, MaxLateDelay);
	Made->ReflectionsGain = Reverb.EchoGain;
	Made->Gain = Reverb.Gain;
	Made->GainHF = 1.f - Reverb.Treble; // The engine's built-in reverb takes this one the other way round.
	Made->DecayHFRatio = Reverb.Treble;
	Made->AirAbsorptionGainHF = Reverb.Treble;
	return Made;
}

void UReverbSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const FPlayableMap* Map = USweepSnipeSettings::Get().FindMap(InWorld.GetOutermost()->GetName());
	if (Map && InWorld.GetNetMode() != NM_DedicatedServer) // As a play-in-editor server is.
	{
		Effect = MakeEffect(this, Map->Reverb);
		UGameplayStatics::ActivateReverbEffect(&InWorld, Effect, ReverbTag, 0.f, 1.f, 0.f);
	}
}

void UReverbSubsystem::Deinitialize()
{
	if (Effect)
	{
		// The audio device outlives the map.
		UGameplayStatics::DeactivateReverbEffect(GetWorld(), ReverbTag);
		Effect = nullptr;
	}
	Super::Deinitialize();
}

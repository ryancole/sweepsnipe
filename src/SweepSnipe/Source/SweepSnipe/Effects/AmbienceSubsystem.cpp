// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/AmbienceSubsystem.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Game/SweepSnipeGameState.h"
#include "Kismet/GameplayStatics.h"
#include "Settings/PlayerSettings.h"
#include "Settings/SweepSnipeSettings.h"
#include "Sound/SoundBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeAmbience, Log, All);

namespace
{
	/** About as long as the menu's music takes to go, and to come back. */
	constexpr float FadeInSeconds = 3.f;
	constexpr float FadeOutSeconds = 1.5f;
	/** To a volume the player is choosing. */
	constexpr float AdjustSeconds = 0.1f;
}

bool UAmbienceSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE) && !IsRunningDedicatedServer();
}

TStatId UAmbienceSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAmbienceSubsystem, STATGROUP_Tickables);
}

const FPlayableMap* UAmbienceSubsystem::FindMap() const
{
	return USweepSnipeSettings::Get().FindMap(GetWorldRef().GetOutermost()->GetName());
}

float UAmbienceSubsystem::GetVolume()
{
	return USweepSnipeSettings::Get().AmbienceVolume * UPlayerSettings::Get().GetAmbienceVolume();
}

void UAmbienceSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const FPlayableMap* Map = FindMap();
	if (!Map || InWorld.GetNetMode() == NM_DedicatedServer) // As a play-in-editor server is.
	{
		return;
	}
	auto Load = [this](const FSoftObjectPath& Path)
	{
		if (USoundBase* Sound = Cast<USoundBase>(Path.TryLoad()))
		{
			Sounds.AddUnique(Sound);
		}
	};
	Load(Map->AmbienceBed);
	for (const FAmbientSource& Source : Map->Ambience)
	{
		for (const FSoftObjectPath& Path : Source.Sounds)
		{
			Load(Path);
		}
	}
}

void UAmbienceSubsystem::Deinitialize()
{
	for (UAudioComponent* Component : Playing)
	{
		if (Component)
		{
			Component->Stop();
		}
	}
	Playing.Empty();
	Super::Deinitialize();
}

void UAmbienceSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const FPlayableMap* Map = Sounds.IsEmpty() ? nullptr : FindMap();
	const ASweepSnipeGameState* State = GetWorldRef().GetGameState<ASweepSnipeGameState>();
	if (!Map || !State || !State->HasActorBegunPlay()) // Until the match state has arrived, it could still be the lobby.
	{
		return;
	}

	const bool bWanted = !State->IsInLobby() && GetVolume() > 0.f;
	if (bWanted != bPlaying)
	{
		bPlaying = bWanted;
		bWanted ? Start(*Map) : Stop();
	}
	if (!bPlaying)
	{
		return;
	}

	Playing.RemoveAll([](const UAudioComponent* Component) { return !IsValid(Component); });
	if (Volume != GetVolume())
	{
		Volume = GetVolume();
		for (UAudioComponent* Component : Playing)
		{
			Component->AdjustVolume(AdjustSeconds, Volume);
		}
	}

	if (bBinaural != UPlayerSettings::Get().IsBinaural())
	{
		bBinaural = !bBinaural;
		RestartPlaced();
	}

	for (int32 Index = 0; Index < Waits.Num() && Index < Map->Ambience.Num(); ++Index)
	{
		const FAmbientSource& Source = Map->Ambience[Index];
		if (!Source.IsLoop() && (Waits[Index] -= DeltaTime) <= 0.f)
		{
			Waits[Index] = FMath::FRandRange(Source.MinWaitSeconds, Source.MaxWaitSeconds);
			PlayOccasional(Source);
		}
	}
}

void UAmbienceSubsystem::Start(const FPlayableMap& Map)
{
	Volume = GetVolume();
	bBinaural = UPlayerSettings::Get().IsBinaural();
	auto FadeIn = [this](UAudioComponent* Component, float StartTime)
	{
		if (Component) // Null without an audio device.
		{
			Component->FadeIn(FadeInSeconds, Volume, StartTime); // It starts over, so it has to be told where.
			Playing.Add(Component);
		}
	};
	if (USoundBase* Bed = Cast<USoundBase>(Map.AmbienceBed.ResolveObject()))
	{
		FadeIn(UGameplayStatics::SpawnSound2D(this, Bed), 0.f);
	}
	Waits.Reset();
	for (const FAmbientSource& Source : Map.Ambience)
	{
		// The first of each comes anywhere in its wait, so a match doesn't open with all of them.
		Waits.Add(FMath::FRandRange(0.f, Source.MaxWaitSeconds));
		USoundBase* Sound = Source.IsLoop() && !Source.Sounds.IsEmpty() ? Cast<USoundBase>(Source.Sounds[0].ResolveObject()) : nullptr;
		if (!Sound)
		{
			continue;
		}
		for (const FVector& Place : Source.Places)
		{
			// Each from somewhere else in the loop: together they would sound like one.
			FadeIn(UGameplayStatics::SpawnSoundAtLocation(this, Sound, Place, FRotator::ZeroRotator, Source.Volume), FMath::FRandRange(0.f, Sound->GetDuration()));
		}
	}
	UE_LOG(LogSweepSnipeAmbience, Log, TEXT("Ambience starts in %s: %d sounds all the time"), *GetWorldRef().GetMapName(), Playing.Num());
}

void UAmbienceSubsystem::Stop()
{
	for (UAudioComponent* Component : Playing)
	{
		if (IsValid(Component))
		{
			Component->FadeOut(FadeOutSeconds, 0.f);
		}
	}
	Playing.Empty(); // They destroy themselves.
	UE_LOG(LogSweepSnipeAmbience, Log, TEXT("Ambience stops in %s"), *GetWorldRef().GetMapName());
}

void UAmbienceSubsystem::RestartPlaced()
{
	for (UAudioComponent* Component : Playing)
	{
		if (Component->bAllowSpatialization && Component->Sound && Component->Sound->IsLooping()) // Not the bed.
		{
			Component->FadeIn(AdjustSeconds, Volume, FMath::FRandRange(0.f, Component->Sound->GetDuration()));
		}
	}
}

void UAmbienceSubsystem::PlayOccasional(const FAmbientSource& Source)
{
	if (Source.Sounds.IsEmpty() || Source.Places.IsEmpty())
	{
		return;
	}
	USoundBase* Sound = Cast<USoundBase>(Source.Sounds[FMath::RandHelper(Source.Sounds.Num())].ResolveObject());
	const FVector& Place = Source.Places[FMath::RandHelper(Source.Places.Num())];
	if (UAudioComponent* Component = Sound ? UGameplayStatics::SpawnSoundAtLocation(this, Sound, Place, FRotator::ZeroRotator, Source.Volume, FMath::FRandRange(0.92f, 1.08f)) : nullptr)
	{
		Component->AdjustVolume(0.f, Volume);
		Playing.Add(Component);
		UE_LOG(LogSweepSnipeAmbience, Verbose, TEXT("%s from %s"), *Sound->GetName(), *Place.ToCompactString());
	}
}

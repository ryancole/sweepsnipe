// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/ShotAudio.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Settings/SweepSnipeSettings.h"
#include "Sound/SoundBase.h"

namespace
{
	USoundBase* LoadSound(const FSoftObjectPath& Path)
	{
		if (Path.IsNull())
		{
			return nullptr;
		}
		static TMap<FSoftObjectPath, TWeakObjectPtr<USoundBase>> Cache;
		TWeakObjectPtr<USoundBase>& Entry = Cache.FindOrAdd(Path);
		if (!Entry.IsValid())
		{
			Entry = Cast<USoundBase>(Path.TryLoad());
		}
		return Entry.Get();
	}

	bool CanPlay(const UWorld* World)
	{
		return World && World->GetNetMode() != NM_DedicatedServer;
	}

	const FSoftObjectPath& HitSound(SweepSnipe::EHitCue Cue)
	{
		const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
		switch (Cue)
		{
		case SweepSnipe::EHitCue::ShieldHit: return Settings.ShieldHitSound;
		case SweepSnipe::EHitCue::ShieldBreak: return Settings.ShieldBreakSound;
		case SweepSnipe::EHitCue::Headshot: return Settings.HeadshotSound;
		case SweepSnipe::EHitCue::BodyHit:
		default: return Settings.BodyHitSound;
		}
	}
}

namespace ShotAudio
{
	void PlayAt(UWorld* World, const FSoftObjectPath& Sound, const FVector& Location, float Volume)
	{
		if (!CanPlay(World) || Volume <= 0.f)
		{
			return;
		}
		if (USoundBase* Asset = LoadSound(Sound))
		{
			UGameplayStatics::PlaySoundAtLocation(World, Asset, Location, Volume);
		}
	}

	void Play2D(UWorld* World, const FSoftObjectPath& Sound, float Volume)
	{
		if (!CanPlay(World) || Volume <= 0.f)
		{
			return;
		}
		if (USoundBase* Asset = LoadSound(Sound))
		{
			UGameplayStatics::PlaySound2D(World, Asset, Volume);
		}
	}

	void PlayImpact(UWorld* World, const FVector& Location, bool bRicochet)
	{
		const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
		PlayAt(World, bRicochet ? Settings.RicochetSound : Settings.WorldImpactSound, Location);
	}

	void PlayHit(UWorld* World, SweepSnipe::EHitCue Cue, const FVector& Location, const AActor* Shooter)
	{
		if (!CanPlay(World))
		{
			return;
		}
		PlayAt(World, HitSound(Cue), Location);

		// The shooter is usually too far away to hear it at the target, so they get it 2D as confirmation.
		const APlayerController* LocalPlayer = World->GetFirstPlayerController();
		if (Shooter && LocalPlayer && LocalPlayer->GetPawn() == Shooter)
		{
			Play2D(World, HitSound(Cue), USweepSnipeSettings::Get().ShooterHitSoundVolume);
		}
	}

	void PlayNearMiss(UWorld* World, TConstArrayView<FVector> Path, const AActor* Shooter)
	{
		if (!CanPlay(World))
		{
			return;
		}
		const APlayerController* LocalPlayer = World->GetFirstPlayerController();
		if (!LocalPlayer || !LocalPlayer->GetPawn() || LocalPlayer->GetPawn() == Shooter || !LocalPlayer->PlayerCameraManager)
		{
			return;
		}
		const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
		FVector Closest;
		if (SweepSnipe::FindNearMiss(Path, LocalPlayer->PlayerCameraManager->GetCameraLocation(), Settings.NearMissRadiusCm, Closest))
		{
			PlayAt(World, Settings.NearMissSound, Closest);
		}
	}
}

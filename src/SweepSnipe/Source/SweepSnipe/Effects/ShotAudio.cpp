// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/ShotAudio.h"
#include "Effects/Surface.h"
#include "AudioDevice.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Game/SweepSnipeMenuGameMode.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "MetasoundOperatorCacheSubsystem.h"
#include "MetasoundSource.h"
#include "Player/LocalPlayer.h"
#include "Replay/SweepSnipeReplayController.h"
#include "Settings/SweepSnipeSettings.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundWave.h"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeShotAudio, Log, All);

namespace
{
	/** How far ClearOfSurface moves a sound (cm): enough to be off the surface also when it's seen at a shallow angle. */
	constexpr double SurfaceMargin = 10.0;

	/**
	 * How many of each MetaSound are ready to play. They're used again. Eight players' steps can overlap, two each and all on one surface, and so can
	 * their shots, which are long; then comes the bolt after each. The rest are short, and seldom heard together.
	 */
	constexpr int32 MostAtOnce = 16;
	constexpr int32 BoltsAtOnce = 8;
	constexpr int32 OthersAtOnce = 4;
	/** The engine keeps no more than this, set in DefaultEngine.ini, and drops the oldest without a word. */
	constexpr int32 MostReady = 112;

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

	/** The main menu's fight is silent: it would never stop. */
	bool IsHeard(const UWorld* World)
	{
		return World && World->GetNetMode() != NM_DedicatedServer && !World->GetAuthGameMode<ASweepSnipeMenuGameMode>();
	}

	/** Nor is a jump in a replay, where everything that has happened by then would sound at once. */
	bool CanPlay(const UWorld* World)
	{
		return IsHeard(World) && !ASweepSnipeReplayController::IsJumping(*World);
	}

	FSoftObjectPath HitSound(SweepSnipe::EHitCue Cue)
	{
		static int32 ShieldHitPlace = 0;
		const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
		switch (Cue)
		{
		case SweepSnipe::EHitCue::ShieldHit: return ShotAudio::NextVariation(Settings.ShieldHitSounds, ShieldHitPlace);
		case SweepSnipe::EHitCue::ShieldBreak: return Settings.ShieldBreakSound;
		case SweepSnipe::EHitCue::Headshot: return Settings.HeadshotSound;
		case SweepSnipe::EHitCue::BodyHit:
		default: return Settings.BodyHitSound;
		}
	}
}

bool UShotAudioSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UShotAudioSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!CanPlay(&InWorld))
	{
		return;
	}

	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	TArray<const FSoftObjectPath*> Paths = {
		&Settings.DryFireSound, &Settings.ZoomInSound, &Settings.ZoomOutSound, &Settings.ReloadSound,
		&Settings.NearMissSound, &Settings.RicochetSound,
		&Settings.ShieldBreakSound, &Settings.BodyHitSound, &Settings.HeadshotSound, &Settings.LowShieldWarningSound,
		&Settings.ShieldRechargeSound, &Settings.GrenadeThrowSound, &Settings.GrenadeBounceSound, &Settings.GrenadeStickSound,
		&Settings.GrenadeFuseSound, &Settings.GrenadeExplosionSound, &Settings.GrenadePickupSound,
		&Settings.WeaponSwitchSound, &Settings.LauncherFireSound, &Settings.LauncherLoadSound, &Settings.LauncherFeedSound, &Settings.LauncherPickupSound,
		&Settings.RocketFlightSound, &Settings.RocketExplosionSound,
		&Settings.CasingBounceSound, &Settings.VentSound, &Settings.MeleeSwingSound, &Settings.MeleeHitSound, &Settings.LobbyJoinSound, &Settings.LobbyReadySound,
	};
	for (const TArray<FSoftObjectPath>* Variations : { &Settings.FireSounds, &Settings.CycleSounds,
		&Settings.ShieldHitSounds, &Settings.DeathCrySounds, &Settings.FallScreamSounds, &Settings.BodyThudSounds })
	{
		for (const FSoftObjectPath& Variation : *Variations)
		{
			Paths.Add(&Variation);
		}
	}
	TSet<FSoftObjectPath> Steps;
	for (const TPair<ESurface, FSurfaceFootsteps>& Footsteps : Settings.Footsteps)
	{
		for (const FSoftObjectPath& Variation : Footsteps.Value.Sounds)
		{
			Paths.Add(&Variation);
			Steps.Add(Variation);
		}
	}
	for (const TPair<ESurface, FSurfaceImpact>& Impact : Settings.BulletImpacts)
	{
		for (const FSoftObjectPath& Variation : Impact.Value.Sounds)
		{
			Paths.Add(&Variation);
		}
	}
	for (const TPair<EAnnouncement, FAnnouncerLines>& Lines : Settings.AnnouncerLines)
	{
		for (const FSoftObjectPath& Line : Lines.Value.Sounds)
		{
			Paths.Add(&Line);
		}
	}
	int32 NumReady = 0;
	for (const FSoftObjectPath* Path : Paths)
	{
		USoundBase* Sound = LoadSound(*Path);
		if (!Sound)
		{
			continue;
		}
		Sounds.AddUnique(Sound);
		if (UMetaSoundSource* MetaSound = Cast<UMetaSoundSource>(Sound))
		{
			// Made while it plays, and the engine would only start to build what makes it at that moment: the sound would be late.
			ShotAudio::PrepareWaves(*MetaSound);
			if (UMetaSoundCacheSubsystem* Cache = FAudioDevice::GetSubsystem<UMetaSoundCacheSubsystem>(InWorld.GetAudioDevice()))
			{
				const int32 Num = Steps.Contains(*Path) || Settings.FireSounds.Contains(*Path) ? MostAtOnce
					: Settings.CycleSounds.Contains(*Path) ? BoltsAtOnce : OthersAtOnce;
				Cache->TouchOrPrecacheMetaSound(MetaSound, Num);
				NumReady += Num;
			}
			continue;
		}
		ShotAudio::PrepareWaves(*Sound);
		UGameplayStatics::PrimeSound(Sound);
	}
	UE_CLOG(NumReady > MostReady, LogSweepSnipeShotAudio, Warning, TEXT("%d MetaSounds can't all be ready: the engine keeps %d, and the others start late"), NumReady, MostReady);
}

USoundAttenuation* UShotAudioSubsystem::GetPanned(const USoundBase& Sound)
{
	const USoundAttenuation* Usual = Sound.AttenuationSettings;
	if (!Usual)
	{
		return nullptr;
	}
	TObjectPtr<USoundAttenuation>& Copy = Panned.FindOrAdd(Usual);
	if (!Copy)
	{
		Copy = NewObject<USoundAttenuation>(this);
		Copy->Attenuation = Usual->Attenuation;
		Copy->Attenuation.SpatializationAlgorithm = SPATIALIZATION_Default;
	}
	return Copy;
}

namespace ShotAudio
{
	void PrepareWaves(USoundBase& Sound)
	{
		TArray<UObject*> Waves = { &Sound };
		if (Sound.IsA<UMetaSoundSource>())
		{
			Waves.Reset();
			FReferenceFinder(Waves, nullptr, false, true).FindReferences(&Sound); // The recordings it plays.
		}
		for (UObject* Object : Waves)
		{
			if (USoundWave* Wave = Cast<USoundWave>(Object); Wave && !Wave->bProcedural)
			{
				// Uncooked runs (the editor binary) build a wave's compressed audio from editor data the first time it's
				// needed, which made the first shot start late. Build it and load it into memory now, while the map loads.
				const FName Format = Wave->GetRuntimeFormat();
				Wave->GetCompressedData(Format);
				Wave->InitAudioResource(Format);
			}
		}
	}

	FSoftObjectPath NextVariation(TConstArrayView<FSoftObjectPath> Variations, int32& Place)
	{
		return Variations.IsEmpty() ? FSoftObjectPath() : Variations[Place++ % Variations.Num()];
	}

	FVector ClearOfSurface(const UWorld& World, const FVector& Location, const FVector& Listener)
	{
		const double Distance = FVector::Dist(Location, Listener);
		if (Distance < 2.0 * SurfaceMargin)
		{
			return Location;
		}
		// From the listener, as a line that starts on a surface may or may not hit it.
		FHitResult Hit;
		const bool bBlocked = World.LineTraceSingleByChannel(Hit, Listener, Location, ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(SweepSnipeSoundSurface)))
			&& Hit.Distance < Distance - SurfaceMargin;
		return Location + (Listener - Location) / Distance * (bBlocked ? -SurfaceMargin : SurfaceMargin);
	}

	void PlayAt(UWorld* World, const FSoftObjectPath& Sound, const FVector& Location, float Volume, float Pitch, bool bOwn)
	{
		if (!CanPlay(World) || Volume <= 0.f)
		{
			return;
		}
		if (USoundBase* Asset = LoadSound(Sound))
		{
			const APlayerController* LocalPlayer = World->GetFirstPlayerController();
			const APlayerCameraManager* Camera = LocalPlayer ? LocalPlayer->PlayerCameraManager : nullptr;
			UShotAudioSubsystem* Audio = bOwn ? World->GetSubsystem<UShotAudioSubsystem>() : nullptr;
			UGameplayStatics::PlaySoundAtLocation(World, Asset, Camera ? ClearOfSurface(*World, Location, Camera->GetCameraLocation()) : Location, Volume, Pitch,
				0.f, Audio ? Audio->GetPanned(*Asset) : nullptr);
		}
	}

	UAudioComponent* PlayAttached(const FSoftObjectPath& Sound, USceneComponent* Component, FName Bone)
	{
		const UWorld* World = Component ? Component->GetWorld() : nullptr;
		USoundBase* Asset = IsHeard(World) ? LoadSound(Sound) : nullptr;
		// What goes on, such as a rocket's flight, is still to be heard after a jump.
		return Asset && (CanPlay(World) || Asset->IsLooping()) ? UGameplayStatics::SpawnSoundAttached(Asset, Component, Bone, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, /*bStopWhenAttachedToDestroyed*/ true) : nullptr;
	}

	UAudioComponent* Start2D(UWorld* World, const FSoftObjectPath& Sound)
	{
		USoundBase* Asset = CanPlay(World) ? LoadSound(Sound) : nullptr;
		return Asset ? UGameplayStatics::SpawnSound2D(World, Asset) : nullptr;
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

	void PlayDeathCry(USceneComponent* Body, FName Head, bool bFell)
	{
		static int32 CryPlace = 0;
		static int32 ScreamPlace = 0;
		const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
		PlayAttached(bFell ? NextVariation(Settings.FallScreamSounds, ScreamPlace) : NextVariation(Settings.DeathCrySounds, CryPlace), Body, Head);
	}

	void PlayImpact(UWorld* World, const FVector& Location, bool bRicochet, ESurface Surface)
	{
		static int32 Place = 0;
		PlayAt(World, bRicochet ? USweepSnipeSettings::Get().RicochetSound : NextVariation(SweepSnipe::GetBulletImpact(Surface).Sounds, Place), Location);
	}

	void PlayHit(UWorld* World, SweepSnipe::EHitCue Cue, const FVector& Location, const AActor* Shooter)
	{
		if (!CanPlay(World))
		{
			return;
		}
		// Asked for once, so that both copies are the same variation.
		const FSoftObjectPath Sound = HitSound(Cue);
		PlayAt(World, Sound, Location);

		// The shooter is usually too far away to hear it at the target, so they get it 2D as confirmation.
		if (Shooter && SweepSnipe::IsFirstPerson(Shooter))
		{
			Play2D(World, Sound, USweepSnipeSettings::Get().ShooterHitSoundVolume);
		}
	}

	void PlayNearMiss(UWorld* World, TConstArrayView<FVector> Path, const AActor* Shooter)
	{
		if (!CanPlay(World))
		{
			return;
		}
		const APlayerController* LocalPlayer = World->GetFirstPlayerController();
		// Whoever flies through a replay hears them too, but not those of the player they look through.
		if (!LocalPlayer || (!LocalPlayer->GetPawn() && !World->IsPlayingReplay()) || SweepSnipe::IsFirstPerson(Shooter) || !LocalPlayer->PlayerCameraManager)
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

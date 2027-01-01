// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/PlayerVoiceComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/PlayerController.h"
#include "Online/VoiceChat.h"
#include "Player/SweepSnipeCharacter.h"
#include "Settings/PlayerSettings.h"
#include "Settings/SweepSnipeSettings.h"
#include "Sound/SoundAttenuation.h"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipePlayerVoice, Log, All);

namespace
{
	/** Sent this far past where a voice falls silent, so that nobody walks into the middle of a word (cm). */
	constexpr float SendMargin = 500.f;

	/** What a wall does to a voice: the same as to every other sound (scripts/editor/set_occlusion.py). */
	constexpr float WallLowPassHz = 1500.f;
	constexpr float WallVolume = 0.7f;
	constexpr float WallSeconds = 0.15f;

	/** How much of a voice goes to the map's reverb: little, to keep it clear. */
	constexpr float ReverbSend = 0.15f;
}

FSoundAttenuationSettings SweepSnipe::Voice::MakeAttenuation(bool bForEveryone)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	FSoundAttenuationSettings Attenuation;
	Attenuation.bAttenuate = !bForEveryone;
	Attenuation.bSpatialize = !bForEveryone;
	Attenuation.SpatializationAlgorithm = bForEveryone ? SPATIALIZATION_Default : SPATIALIZATION_HRTF; // As set_binaural.py does.
	Attenuation.AttenuationShape = EAttenuationShape::Sphere;
	Attenuation.AttenuationShapeExtents = FVector(Settings.VoiceFullVolumeMetres * 100.f, 0.0, 0.0);
	Attenuation.FalloffDistance = FMath::Max(1.f, Settings.VoiceRangeMetres - Settings.VoiceFullVolumeMetres) * 100.f;
	Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
	Attenuation.dBAttenuationAtMax = -30.f;
	Attenuation.FalloffMode = ENaturalSoundFalloffMode::Silent;
	Attenuation.bEnableOcclusion = !bForEveryone;
	Attenuation.OcclusionTraceChannel = ECC_Visibility;
	Attenuation.OcclusionLowPassFilterFrequency = WallLowPassHz;
	Attenuation.OcclusionVolumeAttenuation = WallVolume;
	Attenuation.OcclusionInterpolationTime = WallSeconds;
	Attenuation.bEnableReverbSend = true;
	Attenuation.ReverbSendMethod = EReverbSendMethod::Manual;
	Attenuation.ManualReverbSendLevel = bForEveryone ? 0.f : ReverbSend;
	return Attenuation;
}

bool SweepSnipe::Voice::CanHear(bool bForEveryone, const AActor* Listener, const AActor* Speaker)
{
	const float Range = USweepSnipeSettings::Get().VoiceRangeMetres * 100.f + SendMargin;
	return bForEveryone || (Listener && Speaker && FVector::DistSquared(Listener->GetActorLocation(), Speaker->GetActorLocation()) <= FMath::Square(Range));
}

bool SweepSnipe::Voice::IsFrom(const FUniqueNetId* Sender, const APlayerController* Player)
{
	const AGameStateBase* State = Player && Player->PlayerState ? Player->GetWorld()->GetGameState() : nullptr;
	if (!Sender || !Sender->IsValid() || !State)
	{
		return false;
	}
	auto IsNamed = [Sender](const APlayerState* Who) { return Who && Who->GetUniqueId().IsValid() && *Who->GetUniqueId() == *Sender; };
	return IsNamed(Player->PlayerState) && !State->PlayerArray.ContainsByPredicate([&](const APlayerState* Other)
	{
		return Other != Player->PlayerState && IsNamed(Other);
	});
}

UPlayerVoiceComponent::UPlayerVoiceComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UPlayerVoiceComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer || GetWorld()->IsPlayingReplay()) // Replays have no voices.
	{
		SetComponentTickEnabled(false);
		return;
	}
	Settings.ComponentToAttachTo = Mouth;
	Settings.AttenuationSettings = NewObject<USoundAttenuation>(this);
	Settings.AttenuationSettings->Attenuation = SweepSnipe::Voice::MakeAttenuation(false);
	UpdatePlacement();
}

void UPlayerVoiceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Silence(); // The engine keeps the sound otherwise, and with it this world.
	Super::EndPlay(EndPlayReason);
}

void UPlayerVoiceComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	APlayerState* Player = GetOwner<APlayerState>();
	const APlayerController* Local = GetWorld()->GetFirstPlayerController();
	if (!Player || Player->IsABot() || (Local && Local->PlayerState == Player))
	{
		return;
	}
	// Their id arrives after they do.
	if (Player->GetUniqueId().IsValid() && !UVOIPStatics::GetVOIPTalkerForPlayer(Player->GetUniqueId()))
	{
		RegisterWithPlayerState(Player);
		FVoiceChat::Restart(GetWorld(), *Player->GetUniqueId());
	}
	UpdatePlacement();
}

void UPlayerVoiceComponent::UpdatePlacement()
{
	const APlayerState* Player = GetOwner<APlayerState>();
	// Between pawns, it stays where it was.
	if (const ASweepSnipeCharacter* Character = Player ? Cast<ASweepSnipeCharacter>(Player->GetPawn()) : nullptr; Character && Mouth)
	{
		Mouth->SetWorldLocation(Character->GetHeadCenter());
	}

	const ASweepSnipeGameState* State = GetWorld()->GetGameState<ASweepSnipeGameState>();
	bForEveryone = State && State->IsVoiceForEveryone();
	if (bBinaural != UPlayerSettings::Get().IsBinaural())
	{
		bBinaural = !bBinaural;
		Silence(); // As below.
	}
	if (Settings.AttenuationSettings && bool(Settings.AttenuationSettings->Attenuation.bAttenuate) == bForEveryone)
	{
		Settings.AttenuationSettings->Attenuation = SweepSnipe::Voice::MakeAttenuation(bForEveryone);
		if (bBinaural)
		{
			Silence(); // A sound can't change to or from binaural as it plays. The next packet starts another.
		}
		else if (UAudioComponent* Playing = Audio.Get())
		{
			Playing->AdjustAttenuation(Settings.AttenuationSettings->Attenuation);
		}
	}
}

void UPlayerVoiceComponent::OnTalkingBegin(UAudioComponent* AudioComponent)
{
	Super::OnTalkingBegin(AudioComponent);
	Audio = AudioComponent;
	bTalking = true;
	const APlayerState* Player = GetOwner<APlayerState>();
	UE_LOG(LogSweepSnipePlayerVoice, Verbose, TEXT("%s talks, %s"), Player ? *Player->GetPlayerName() : TEXT("Someone"),
		bForEveryone ? TEXT("to everyone") : *FString::Printf(TEXT("from %s"), *Mouth->GetComponentLocation().ToCompactString()));
}

void UPlayerVoiceComponent::OnTalkingEnd()
{
	Super::OnTalkingEnd();
	const APlayerState* Player = GetOwner<APlayerState>();
	UE_LOG(LogSweepSnipePlayerVoice, Verbose, TEXT("%s stops talking"), Player ? *Player->GetPlayerName() : TEXT("Someone"));
	Audio.Reset();
	bTalking = false;
}

void UPlayerVoiceComponent::Silence()
{
	// The sound belongs to a synth component that the voice engine makes for each speaker, and makes again if it's gone.
	if (UActorComponent* Synth = Audio.IsValid() ? Audio->GetTypedOuter<UActorComponent>() : nullptr)
	{
		Synth->DestroyComponent();
	}
	Audio.Reset();
	bTalking = false;
}

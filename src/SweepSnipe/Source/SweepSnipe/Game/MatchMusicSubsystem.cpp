// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/MatchMusicSubsystem.h"
#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Player/SweepSnipePlayerController.h"
#include "Replay/SweepSnipeReplayController.h"
#include "Settings/PlayerSettings.h"
#include "Settings/SweepSnipeSettings.h"
#include "Sound/SoundBase.h"

using namespace SweepSnipe;

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeMatchMusic, Log, All);

namespace
{
	/** When the next cue comes, or the lobby does. */
	constexpr float FadeOutSeconds = 1.f;
	/** To a volume the player is choosing. */
	constexpr float AdjustSeconds = 0.1f;
	/** The countdown's cue is left out if it would start later than this. */
	constexpr float MaxLateSeconds = 1.f;
	/** For a cue that starts part way in, so it doesn't click. */
	constexpr float SkipFadeSeconds = 0.05f;

	const FSoftObjectPath& GetSound(EMatchCue Cue)
	{
		const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
		switch (Cue)
		{
		case EMatchCue::Countdown: return Settings.CountdownCue;
		case EMatchCue::MatchPoint: return Settings.MatchPointCue;
		case EMatchCue::Victory: return Settings.VictoryCue;
		case EMatchCue::Defeat:
		default: return Settings.DefeatCue;
		}
	}
}

void FMatchCues::Jump()
{
	*this = FMatchCues();
	bJumped = true;
}

EMatchCue FMatchCues::Update(const FMatchMoment& Now, float LeadSeconds)
{
	const EMatchCue Cue = Next(Now, LeadSeconds);
	const bool bLate = bJumped && Cue != EMatchCue::Countdown;
	bJumped = false;
	return bLate ? EMatchCue::None : Cue;
}

EMatchCue FMatchCues::Next(const FMatchMoment& Now, float LeadSeconds)
{
	if (Now.Phase != Phase)
	{
		Phase = Now.Phase;
		bDone = false;
	}
	if (bDone)
	{
		return EMatchCue::None;
	}
	switch (Phase)
	{
	case EDuelPhase::Countdown:
		if (Now.TimeLeft <= LeadSeconds)
		{
			bDone = true;
			return Now.TimeLeft > LeadSeconds - MaxLateSeconds ? EMatchCue::Countdown : EMatchCue::None;
		}
		break;
	case EDuelPhase::Playing:
		// In a duel to 1 it would be match point all along.
		if (Now.KillsToWin > 1 && Now.MostKills >= Now.KillsToWin - 1)
		{
			bDone = true;
			// Kills and the phase don't arrive together: with enough to win, it's the result that comes next.
			return Now.MostKills == Now.KillsToWin - 1 ? EMatchCue::MatchPoint : EMatchCue::None;
		}
		break;
	case EDuelPhase::MatchOver:
		if (Now.Winner != INDEX_NONE && Now.MySlot != INDEX_NONE)
		{
			bDone = true;
			return Now.Winner == Now.MySlot ? EMatchCue::Victory : EMatchCue::Defeat;
		}
		break;
	default:
		break;
	}
	return EMatchCue::None;
}

bool UMatchMusicSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE) && !IsRunningDedicatedServer();
}

TStatId UMatchMusicSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMatchMusicSubsystem, STATGROUP_Tickables);
}

float UMatchMusicSubsystem::GetVolume()
{
	return USweepSnipeSettings::Get().MatchMusicVolume * UPlayerSettings::Get().GetMusicVolume();
}

void UMatchMusicSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_DedicatedServer || !USweepSnipeSettings::Get().FindMap(InWorld.GetOutermost()->GetName())) // The first as a play-in-editor server is.
	{
		return;
	}
	for (const EMatchCue Cue : { EMatchCue::Countdown, EMatchCue::MatchPoint, EMatchCue::Victory, EMatchCue::Defeat })
	{
		if (USoundBase* Sound = Cast<USoundBase>(GetSound(Cue).TryLoad()))
		{
			Sounds.Add(Sound);
		}
	}
}

void UMatchMusicSubsystem::Deinitialize()
{
	if (Music)
	{
		Music->Stop();
		Music = nullptr;
	}
	Super::Deinitialize();
}

void UMatchMusicSubsystem::HandleJump()
{
	if (IsValid(Music))
	{
		Music->Stop();
	}
	Music = nullptr;
	Line.Reset();
	Cues.Jump();
}

void UMatchMusicSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const UGameInstance* GameInstance = GetWorldRef().GetGameInstance();
	APlayerController* Player = GameInstance ? GameInstance->GetFirstLocalPlayerController() : nullptr;
	// In a replay, from the side of the player the camera is with, wherever it is.
	ASweepSnipeReplayController* Viewer = Cast<ASweepSnipeReplayController>(Player);
	if (Viewer && ASweepSnipeReplayController::IsJumping(GetWorldRef()))
	{
		return;
	}
	const ASweepSnipePlayerState* Mine = Viewer ? Viewer->GetPlayer(Viewer->GetFollowed()) : Player ? Player->GetPlayerState<ASweepSnipePlayerState>() : nullptr;
	const ASweepSnipeGameState* State = GetWorldRef().GetGameState<ASweepSnipeGameState>();
	if (Sounds.IsEmpty() || !Mine || !State || !State->HasActorBegunPlay() || !State->IsDuel())
	{
		return;
	}

	// Music is as long at any speed, so it goes by how long things take to watch.
	const float Speed = Viewer ? Viewer->GetSpeed() : 1.f;
	DeltaTime /= Speed;
	FMatchMoment Now;
	Now.Phase = State->GetDuelPhase();
	Now.TimeLeft = State->GetPhaseTimeLeft() / Speed;
	Now.KillsToWin = State->GetKillsToWin();
	Now.Winner = State->GetWinnerSlot();
	Now.MySlot = Mine->GetDuelSlot();
	for (const APlayerState* Other : State->PlayerArray)
	{
		const ASweepSnipePlayerState* Duelist = Cast<ASweepSnipePlayerState>(Other);
		Now.MostKills = FMath::Max(Now.MostKills, Duelist ? Duelist->GetKills() : 0);
	}

	const float LeadSeconds = USweepSnipeSettings::Get().CountdownCueLeadSeconds;
	UE_CLOG(Now.Phase == EDuelPhase::Playing && LastPhase == EDuelPhase::Countdown, LogSweepSnipeMatchMusic, Verbose, TEXT("Play begins"));
	LastPhase = Now.Phase;
	const EMatchCue Cue = Cues.Update(Now, LeadSeconds);
	if (Cue != EMatchCue::None)
	{
		// The countdown reaches clients with some of it gone. The cue's last beat has to be the start of play all the same.
		const float SkipSeconds = Cue == EMatchCue::Countdown ? FMath::Max(0.f, LeadSeconds - Now.TimeLeft) : 0.f;
		Play(Cue, SkipSeconds);
		// Also without the music, which has a volume of its own. A cue without a line does away with the last one's.
		const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
		Line.Reset();
		if (Cue == EMatchCue::Countdown)
		{
			Line = EAnnouncement::Duel; // The only mode there is.
			LineSeconds = Settings.CountdownLineSeconds - SkipSeconds;
		}
		else if (Cue == EMatchCue::MatchPoint)
		{
			Line = EAnnouncement::MatchPoint;
			LineSeconds = Settings.MatchPointLineSeconds;
		}
	}
	else if (Now.Phase == EDuelPhase::Lobby)
	{
		Stop(); // The menu's music takes over.
		Line.Reset();
	}
	else if (Line && (LineSeconds -= DeltaTime) <= 0.f)
	{
		if (ASweepSnipePlayerController* Listener = Cast<ASweepSnipePlayerController>(Player))
		{
			Listener->AnnounceNow(*Line);
		}
		else if (Viewer)
		{
			Viewer->AnnounceNow(*Line);
		}
		Line.Reset();
	}
	if (IsValid(Music) && Volume != GetVolume())
	{
		Volume = GetVolume();
		Music->AdjustVolume(AdjustSeconds, Volume);
	}
}

void UMatchMusicSubsystem::Play(EMatchCue Cue, float SkipSeconds)
{
	Stop();
	USoundBase* Sound = Cast<USoundBase>(GetSound(Cue).ResolveObject());
	if (!Sound || GetVolume() <= 0.f)
	{
		return;
	}
	Music = UGameplayStatics::CreateSound2D(this, Sound);
	if (Music) // Null without an audio device.
	{
		Music->bIsUISound = !GetWorldRef().IsPlayingReplay(); // So that it pauses with the replay.
		Volume = GetVolume();
		Music->FadeIn(SkipSeconds > 0.f ? SkipFadeSeconds : 0.f, Volume, SkipSeconds);
		UE_LOG(LogSweepSnipeMatchMusic, Log, TEXT("%s, from %.2f s in"), *Sound->GetName(), SkipSeconds);
	}
}

void UMatchMusicSubsystem::Stop()
{
	if (IsValid(Music))
	{
		Music->FadeOut(FadeOutSeconds, 0.f);
	}
	Music = nullptr; // It destroys itself.
}

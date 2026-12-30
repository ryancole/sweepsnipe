// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeGameState.h"
#include "Engine/DemoNetDriver.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "Net/UnrealNetwork.h"
#include "Player/PlayerVoiceComponent.h"
#include "Replay/SweepSnipeReplayController.h"

using namespace SweepSnipe;

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeMessages, Log, All);

void ASweepSnipeGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// The game has no match game modes, only the server does, so clients couldn't find the class.
	DISABLE_REPLICATED_PRIVATE_PROPERTY(AGameStateBase, GameModeClass);
	DOREPLIFETIME(ASweepSnipeGameState, bIsDuel);
	DOREPLIFETIME(ASweepSnipeGameState, bMatchmade);
	DOREPLIFETIME(ASweepSnipeGameState, DuelPhase);
	DOREPLIFETIME(ASweepSnipeGameState, PhaseEndServerTime);
	DOREPLIFETIME(ASweepSnipeGameState, MatchStartServerTime);
	DOREPLIFETIME(ASweepSnipeGameState, MatchEndServerTime);
	DOREPLIFETIME(ASweepSnipeGameState, KillsToWin);
	DOREPLIFETIME(ASweepSnipeGameState, WinnerSlot);
	DOREPLIFETIME(ASweepSnipeGameState, LastResult);
	DOREPLIFETIME_CONDITION(ASweepSnipeGameState, ReplayStartServerTime, COND_ReplayOnly);
}

void ASweepSnipeGameState::PreReplicationForReplay(IRepChangedPropertyTracker& ChangedPropertyTracker)
{
	Super::PreReplicationForReplay(ChangedPropertyTracker);
	const UDemoNetDriver* Recording = GetWorld()->GetDemoNetDriver();
	const double Start = Recording ? GetWorld()->GetTimeSeconds() - Recording->GetDemoCurrentTime() : 0.0;
	if (FMath::Abs(Start - ReplayStartServerTime) > 0.05) // Another replay, rather than rounding.
	{
		ReplayStartServerTime = Start;
	}
}

double ASweepSnipeGameState::GetServerWorldTimeSeconds() const
{
	const UDemoNetDriver* Replay = ReplayStartServerTime > 0.0 && GetWorld()->IsPlayingReplay() ? GetWorld()->GetDemoNetDriver() : nullptr;
	return Replay ? ReplayStartServerTime + Replay->GetDemoCurrentTime() : Super::GetServerWorldTimeSeconds();
}

bool ASweepSnipeGameState::IsCombatAllowed() const
{
	return GetDuelPhase() == EDuelPhase::Playing;
}

bool ASweepSnipeGameState::IsCombatAllowed(const UWorld* World)
{
	const ASweepSnipeGameState* State = World ? World->GetGameState<ASweepSnipeGameState>() : nullptr;
	return !State || State->IsCombatAllowed();
}

float ASweepSnipeGameState::GetPhaseTimeLeft() const
{
	return FMath::Max(0.f, float(PhaseEndServerTime - GetServerWorldTimeSeconds()));
}

float ASweepSnipeGameState::GetMatchSeconds() const
{
	const EDuelPhase Phase = GetDuelPhase();
	if (!bIsDuel || Phase == EDuelPhase::Lobby)
	{
		return 0.f;
	}
	const double Now = Phase == EDuelPhase::MatchOver ? MatchEndServerTime : GetServerWorldTimeSeconds();
	return FMath::Max(0.f, float(Now - MatchStartServerTime));
}

void ASweepSnipeGameState::SetDuelState(const FDuelStatus& Status)
{
	const EDuelPhase OldPhase = GetDuelPhase();
	const EDuelPhase NewPhase = Status.Phase;
	bIsDuel = true;
	DuelPhase = uint8(NewPhase);
	PhaseEndServerTime = GetServerWorldTimeSeconds() + Status.PhaseTimeLeft;
	if (NewPhase == EDuelPhase::Countdown && OldPhase != EDuelPhase::Countdown)
	{
		MatchStartServerTime = PhaseEndServerTime;
	}
	if (NewPhase == EDuelPhase::MatchOver && OldPhase != EDuelPhase::MatchOver)
	{
		MatchEndServerTime = GetServerWorldTimeSeconds();
	}
	KillsToWin = Status.KillsToWin;
	WinnerSlot = int8(Status.Winner);
}

void ASweepSnipeGameState::Multicast_ServerMessage_Implementation(const FText& Text)
{
	UE_LOG(LogSweepSnipeMessages, Log, TEXT("%s"), *Text.ToString());
	if (ServerMessages.Num() >= MaxServerMessages)
	{
		ServerMessages.RemoveAt(0);
	}
	ServerMessages.Add({ Text, GetWorld()->GetTimeSeconds() });
}

ASweepSnipePlayerState::ASweepSnipePlayerState()
{
	Voice = CreateDefaultSubobject<UPlayerVoiceComponent>(TEXT("Voice"));
	Voice->SetMouth(CreateDefaultSubobject<USceneComponent>(TEXT("Mouth")));
}

void ASweepSnipePlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ASweepSnipePlayerState, DuelSlot);
	DOREPLIFETIME(ASweepSnipePlayerState, Rating);
	DOREPLIFETIME(ASweepSnipePlayerState, RatingChange);
	DOREPLIFETIME(ASweepSnipePlayerState, bReady);
	DOREPLIFETIME(ASweepSnipePlayerState, bHost);
	DOREPLIFETIME(ASweepSnipePlayerState, bChangingMap);
	DOREPLIFETIME(ASweepSnipePlayerState, Deaths);
	DOREPLIFETIME(ASweepSnipePlayerState, Assists);
	DOREPLIFETIME_CONDITION(ASweepSnipePlayerState, RecordedAnnouncement, COND_ReplayOnly);
	// Their Steam ID isn't for whoever watches a replay.
	FDoRepLifetimeParams NotInReplays;
	NotInReplays.Condition = COND_SkipReplay;
	NotInReplays.bIsPushBased = true; // As APlayerState has it.
	ResetReplicatedLifetimeProperty(StaticClass(), APlayerState::StaticClass(), TEXT("UniqueId"), NotInReplays, OutLifetimeProps);
}

void ASweepSnipePlayerState::SetReady(bool bNewReady)
{
	bReady = bNewReady;
	ForceNetUpdate(); // Player states only replicate about once a second unless told to.
}

void ASweepSnipePlayerState::SetRating(int32 NewRating)
{
	// The same one again, as when somebody joins, is no news.
	if (Rating != NoRating && NewRating != Rating)
	{
		RatingChange = NewRating - Rating;
	}
	Rating = NewRating;
	ForceNetUpdate();
}

void ASweepSnipePlayerState::ClearRatingChange()
{
	RatingChange = 0;
	ForceNetUpdate();
}

void ASweepSnipePlayerState::SetHost(bool bNewHost)
{
	bHost = bNewHost;
	ForceNetUpdate();
}

void ASweepSnipePlayerState::SetChangingMap(bool bNewChangingMap)
{
	bChangingMap = bNewChangingMap;
	ForceNetUpdate();
}

void ASweepSnipePlayerState::CopyProperties(APlayerState* Other)
{
	Super::CopyProperties(Other);
	if (ASweepSnipePlayerState* State = Cast<ASweepSnipePlayerState>(Other))
	{
		State->AccountId = AccountId;
		State->DuelSlot = DuelSlot;
		State->Rating = Rating;
		State->RatingChange = RatingChange;
		State->bHost = bHost;
	}
}

void ASweepSnipePlayerState::RecordAnnouncement(EAnnouncement What)
{
	if (const TOptional<float> Time = Replay::GetRecordingTime(*GetWorld()))
	{
		RecordedAnnouncement.Time = *Time;
		RecordedAnnouncement.What = What;
		ForceNetUpdate();
	}
}

void ASweepSnipePlayerState::OnRep_RecordedAnnouncement()
{
	if (ASweepSnipeReplayController::IsNow(*GetWorld(), RecordedAnnouncement.Time))
	{
		ASweepSnipeReplayController::NoteAnnouncement(*GetWorld(), this, RecordedAnnouncement.What);
	}
}

void ASweepSnipePlayerState::ResetScores()
{
	SetScore(0.f);
	Deaths = 0;
	Assists = 0;
	ForceNetUpdate();
}

void ASweepSnipePlayerState::CountKill(const AController* Victim, const AController* Killer, TConstArrayView<AController*> Attackers)
{
	auto StateOf = [](const AController* Player) { return Player ? Player->GetPlayerState<ASweepSnipePlayerState>() : nullptr; };
	if (ASweepSnipePlayerState* State = StateOf(Victim))
	{
		++State->Deaths;
		State->ForceNetUpdate();
	}
	if (ASweepSnipePlayerState* State = Killer != Victim ? StateOf(Killer) : nullptr)
	{
		State->SetScore(State->GetScore() + 1.f);
		State->ForceNetUpdate();
	}
	for (const AController* Attacker : Attackers)
	{
		ASweepSnipePlayerState* State = Attacker != Victim && Attacker != Killer ? StateOf(Attacker) : nullptr;
		if (State)
		{
			++State->Assists;
			State->ForceNetUpdate();
		}
	}
}

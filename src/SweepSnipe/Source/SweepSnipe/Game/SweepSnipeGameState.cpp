// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeGameState.h"
#include "Engine/DemoNetDriver.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Net/UnrealNetwork.h"
#include "Player/PlayerVoiceComponent.h"
#include "Replay/SweepSnipeReplayController.h"

#define LOCTEXT_NAMESPACE "SweepSnipeGame"

using namespace SweepSnipe;

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeMessages, Log, All);

#if !UE_BUILD_SHIPPING
namespace
{
	FAutoConsoleCommandWithWorldAndArgs StockMovementCommand(
		TEXT("ss.StockMovement"),
		TEXT("ss.StockMovement [0|1]: whether everyone moves without inertia, as the engine has it. Without a number, the other way from now. Only where the match runs: from a client, ServerExec ss.StockMovement."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ASweepSnipeGameState* State = World && World->GetNetMode() != NM_Client ? World->GetGameState<ASweepSnipeGameState>() : nullptr;
			if (!State)
			{
				UE_LOG(LogSweepSnipeMessages, Display, TEXT("ss.StockMovement only works where the match runs. From a client: ServerExec ss.StockMovement"));
				return;
			}
			State->SetStockMovement(Args.IsEmpty() ? !State->IsStockMovement() : FCString::Atoi(*Args[0]) != 0);
			State->Multicast_ServerMessage(FText::AsCultureInvariant(State->IsStockMovement() ? TEXT("Movement: stock") : TEXT("Movement: inertia")));
		}));
}
#endif

void ASweepSnipeGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// The game has no match game modes, only the server does, so clients couldn't find the class.
	DISABLE_REPLICATED_PRIVATE_PROPERTY(AGameStateBase, GameModeClass);
	DOREPLIFETIME(ASweepSnipeGameState, bIsDuel);
	DOREPLIFETIME(ASweepSnipeGameState, bStockMovement);
	DOREPLIFETIME(ASweepSnipeGameState, bMatchmade);
	DOREPLIFETIME(ASweepSnipeGameState, DuelPhase);
	DOREPLIFETIME(ASweepSnipeGameState, PhaseEndServerTime);
	DOREPLIFETIME(ASweepSnipeGameState, MatchStartServerTime);
	DOREPLIFETIME(ASweepSnipeGameState, MatchEndServerTime);
	DOREPLIFETIME(ASweepSnipeGameState, KillsToWin);
	DOREPLIFETIME(ASweepSnipeGameState, WinnerSlot);
	DOREPLIFETIME(ASweepSnipeGameState, TeamScores);
	DOREPLIFETIME(ASweepSnipeGameState, HostKillsToWin);
	DOREPLIFETIME(ASweepSnipeGameState, WantedBots);
	DOREPLIFETIME(ASweepSnipeGameState, BotDifficulty);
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
	for (int32 Team = 0; Team < NumTeams; ++Team)
	{
		TeamScores[Team] = Status.Scores[Team];
	}
	ForceNetUpdate();
}

int32 ASweepSnipeGameState::GetTeamScore(int32 Team) const
{
	if (Team < 0 || Team >= NumTeams)
	{
		return 0;
	}
	if (TeamScores[Team] != NoScore)
	{
		return TeamScores[Team];
	}
	int32 Kills = 0;
	for (const ASweepSnipePlayerState* Player : GetTeamPlayers(Team))
	{
		Kills += Player->GetKills();
	}
	return Kills;
}

TArray<const ASweepSnipePlayerState*> ASweepSnipeGameState::GetTeamPlayers(int32 Team) const
{
	TArray<const ASweepSnipePlayerState*> Players;
	for (const APlayerState* Someone : PlayerArray)
	{
		const ASweepSnipePlayerState* Player = Cast<ASweepSnipePlayerState>(Someone);
		if (Player && Player->GetDuelSlot() != INDEX_NONE && Player->GetTeam() == Team)
		{
			Players.Add(Player);
		}
	}
	Players.Sort([](const ASweepSnipePlayerState& A, const ASweepSnipePlayerState& B) { return A.GetDuelSlot() < B.GetDuelSlot(); });
	return Players;
}

bool ASweepSnipeGameState::HasTeammates() const
{
	for (int32 Team = 0; Team < NumTeams; ++Team)
	{
		if (GetTeamPlayers(Team).Num() > 1)
		{
			return true;
		}
	}
	return false;
}

FText ASweepSnipeGameState::GetTeamText(int32 Team)
{
	return Team == 0 ? LOCTEXT("RedTeam", "Red team") : LOCTEXT("BlueTeam", "Blue team");
}

void ASweepSnipeGameState::SetHostKillsToWin(int32 Kills)
{
	HostKillsToWin = Kills;
	ForceNetUpdate();
}

void ASweepSnipeGameState::SetWantedBots(int32 Team, int32 Count)
{
	if (Team >= 0 && Team < NumTeams)
	{
		WantedBots[Team] = Count;
		ForceNetUpdate();
	}
}

void ASweepSnipeGameState::SetBotDifficulty(EBotDifficulty Difficulty)
{
	BotDifficulty = Difficulty;
	ForceNetUpdate();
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
	DOREPLIFETIME(ASweepSnipePlayerState, Team);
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

void ASweepSnipePlayerState::SetTeam(int32 NewTeam)
{
	Team = int8(NewTeam);
	ForceNetUpdate();
}

bool ASweepSnipePlayerState::IsTeammate(const APlayerState* Other) const
{
	const ASweepSnipePlayerState* Player = Cast<ASweepSnipePlayerState>(Other);
	return Player && Player != this && GetTeam() != INDEX_NONE && Player->GetTeam() == GetTeam();
}

bool ASweepSnipePlayerState::AreTeammates(const AActor* One, const AActor* Other)
{
	const APawn* First = Cast<APawn>(One);
	const APawn* Second = Cast<APawn>(Other);
	const ASweepSnipePlayerState* State = First ? First->GetPlayerState<ASweepSnipePlayerState>() : nullptr;
	return State && Second && State->IsTeammate(Second->GetPlayerState());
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
		State->Team = Team;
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
	const ASweepSnipePlayerState* Dead = StateOf(Victim);
	auto IsFriend = [Dead](const ASweepSnipePlayerState* Player) { return Dead && Dead->IsTeammate(Player); };
	if (ASweepSnipePlayerState* State = StateOf(Victim))
	{
		++State->Deaths;
		State->ForceNetUpdate();
	}
	if (ASweepSnipePlayerState* State = Killer != Victim ? StateOf(Killer) : nullptr; State && !IsFriend(State))
	{
		State->SetScore(State->GetScore() + 1.f);
		State->ForceNetUpdate();
	}
	for (const AController* Attacker : Attackers)
	{
		ASweepSnipePlayerState* State = Attacker != Victim && Attacker != Killer ? StateOf(Attacker) : nullptr;
		if (State && !IsFriend(State))
		{
			++State->Assists;
			State->ForceNetUpdate();
		}
	}
}

#undef LOCTEXT_NAMESPACE

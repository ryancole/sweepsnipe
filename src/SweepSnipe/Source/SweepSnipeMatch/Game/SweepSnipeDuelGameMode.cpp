// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeDuelGameMode.h"
#include "Combat/VitalsComponent.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "Online/ReplayUploader.h"
#include "Online/ResultReporter.h"
#include "Player/SweepSnipeCharacter.h"
#include "Replay/MatchReplay.h"
#include "Settings/SweepSnipeMatchSettings.h"
#include "Weapons/ItemPickup.h"
#include "Weapons/Rocket.h"
#include "Weapons/SniperRifleComponent.h"
#include "Weapons/StickyGrenade.h"

#define LOCTEXT_NAMESPACE "SweepSnipeGame"

using namespace SweepSnipe;

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeDuel, Log, All);

namespace
{
	/**
	 * Everyone dropping out within this many seconds is more likely our network than them. Short, as someone whose
	 * opponents have left may well leave next, which mustn't undo their win.
	 */
	constexpr double BothLeftSeconds = 2.0;

	const TCHAR* PhaseName(EDuelPhase Phase)
	{
		switch (Phase)
		{
		case EDuelPhase::Lobby: return TEXT("Lobby");
		case EDuelPhase::Countdown: return TEXT("Countdown");
		case EDuelPhase::Playing: return TEXT("Playing");
		case EDuelPhase::MatchOver: return TEXT("MatchOver");
		default: return TEXT("?");
		}
	}

	FDuelParams ParamsFromSettings()
	{
		const USweepSnipeMatchSettings& Settings = USweepSnipeMatchSettings::Get();
		FDuelParams Params;
		Params.KillsToWin = Settings.DuelKillsToWin;
		Params.CountdownSeconds = Settings.DuelCountdownSeconds;
		Params.MatchOverSeconds = Settings.DuelMatchOverSeconds;
		Params.ReadySeconds = Settings.DuelReadySeconds;
		return Params;
	}
}

void ASweepSnipeDuelGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	HostKillsToWin = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("KillsToWin"), 0), 0, MaxKillsToWin);
}

void ASweepSnipeDuelGameMode::InitGameState()
{
	Super::InitGameState();
	Rules = FDuelRules(ParamsFromSettings());
	if (ASweepSnipeGameState* State = GetGameState<ASweepSnipeGameState>())
	{
		State->SetHostKillsToWin(HostKillsToWin);
		State->OnTeamRequested.BindUObject(this, &ASweepSnipeDuelGameMode::ChangeTeam);
		State->OnKillsToWinRequested.BindUObject(this, &ASweepSnipeDuelGameMode::SetHostKillsToWin);
	}
	OnBotsChanged();
	UpdateKillsToWin();
	PublishState();
}

FString ASweepSnipeDuelGameMode::GetTravelOptions() const
{
	return Super::GetTravelOptions() + FString::Printf(TEXT("?KillsToWin=%d"), HostKillsToWin);
}

void ASweepSnipeDuelGameMode::OnBotsChanged()
{
	ASweepSnipeGameState* State = GetGameState<ASweepSnipeGameState>();
	if (!State)
	{
		return; // Not yet: it's told in InitGameState.
	}
	for (int32 Team = 0; Team < NumTeams; ++Team)
	{
		State->SetWantedBots(Team, GetWantedBots(Team));
	}
	State->SetBotDifficulty(GetBotDifficulty());
	UnreadyEveryone(); // It isn't the match they were ready for.
}

int32 ASweepSnipeDuelGameMode::SlotOf(const AController* Controller)
{
	const ASweepSnipePlayerState* State = Controller ? Controller->GetPlayerState<ASweepSnipePlayerState>() : nullptr;
	return State ? State->GetDuelSlot() : INDEX_NONE;
}

int32 ASweepSnipeDuelGameMode::TeamOf(const AController* Controller)
{
	const ASweepSnipePlayerState* State = Controller ? Controller->GetPlayerState<ASweepSnipePlayerState>() : nullptr;
	return State ? State->GetTeam() : INDEX_NONE;
}

bool ASweepSnipeDuelGameMode::IsHuman(const AController* Controller)
{
	return Controller && Controller->PlayerState && !Controller->PlayerState->IsABot();
}

TArray<AController*> ASweepSnipeDuelGameMode::GetDuelists() const
{
	TArray<AController*> Duelists = GetPlayers();
	Duelists.RemoveAll([](const AController* Player) { return SlotOf(Player) == INDEX_NONE; });
	return Duelists;
}

int32 ASweepSnipeDuelGameMode::CountHumans(int32 Team) const
{
	return GetDuelists().FilterByPredicate([Team](const AController* Player) { return IsHuman(Player) && TeamOf(Player) == Team; }).Num();
}

int32 ASweepSnipeDuelGameMode::PickTeam() const
{
	int32 Humans[NumTeams];
	int32 Sizes[NumTeams];
	for (int32 Team = 0; Team < NumTeams; ++Team)
	{
		Humans[Team] = CountHumans(Team);
		Sizes[Team] = FMath::Min(Humans[Team] + GetWantedBots(Team), GetMaxPlayers(Humans[Team]));
	}
	// Equal ones can both be full, of bots too, which make way.
	return Sizes[0] != Sizes[1] ? (Sizes[0] < Sizes[1] ? 0 : 1) : Humans[0] <= Humans[1] ? 0 : 1;
}

int32 ASweepSnipeDuelGameMode::PickSlot() const
{
	const TArray<AController*> Duelists = GetDuelists();
	int32 Slot = 0;
	while (Duelists.ContainsByPredicate([Slot](const AController* Duelist) { return SlotOf(Duelist) == Slot; })
		|| (Record && Record->Players.ContainsByPredicate([Slot](const FMatchRecord::FPlayer& Player) { return Player.Slot == Slot; })))
	{
		++Slot;
	}
	return Slot;
}

void ASweepSnipeDuelGameMode::CountTeams()
{
	int32 Sizes[NumTeams] = {};
	for (const AController* Duelist : GetDuelists())
	{
		const int32 Team = TeamOf(Duelist);
		if (Team >= 0 && Team < NumTeams)
		{
			++Sizes[Team];
		}
	}
	Rules.SetTeamSizes(Sizes[0], Sizes[1]);
}

void ASweepSnipeDuelGameMode::UpdateKillsToWin()
{
	if (Rules.GetPhase() != EDuelPhase::Lobby)
	{
		return;
	}
	int32 Largest = 1;
	for (int32 Team = 0; Team < NumTeams; ++Team)
	{
		const int32 Humans = CountHumans(Team);
		Largest = FMath::Max(Largest, FMath::Min(Humans + GetWantedBots(Team), GetMaxPlayers(Humans)));
	}
	const int32 Kills = HostKillsToWin > 0 ? HostKillsToWin : FMath::Min(USweepSnipeMatchSettings::Get().DuelKillsToWin * Largest, MaxKillsToWin);
	if (Kills != Rules.GetParams().KillsToWin)
	{
		Rules.SetKillsToWin(Kills);
		PublishState();
	}
}

void ASweepSnipeDuelGameMode::SetHostKillsToWin(int32 Kills)
{
	if (Rules.GetPhase() != EDuelPhase::Lobby || IsMatchmade())
	{
		return;
	}
	HostKillsToWin = FMath::Clamp(Kills, 0, MaxKillsToWin);
	if (ASweepSnipeGameState* State = GetGameState<ASweepSnipeGameState>())
	{
		State->SetHostKillsToWin(HostKillsToWin);
	}
	UnreadyEveryone();
	UpdateKillsToWin();
}

void ASweepSnipeDuelGameMode::ChangeTeam(AController& Player, int32 Team)
{
	ASweepSnipePlayerState* State = Player.GetPlayerState<ASweepSnipePlayerState>();
	if (!State || Rules.GetPhase() != EDuelPhase::Lobby || IsMatchmade() || SlotOf(&Player) == INDEX_NONE || Team < 0 || Team >= NumTeams
		|| State->GetTeam() == Team || CountHumans(Team) >= MaxTeamSize)
	{
		return;
	}
	State->SetTeam(Team);
	State->SetReady(false);
	UE_LOG(LogSweepSnipeDuel, Log, TEXT("%s goes to team %d"), *State->GetPlayerName(), Team);
	CountTeams();
}

void ASweepSnipeDuelGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	// Bots give up their places.
	if (ErrorMessage.IsEmpty() && CountHumans(0) + CountHumans(1) >= NumTeams * GetMaxPlayers(0))
	{
		ErrorMessage = TEXT("This match is full.");
	}
}

void ASweepSnipeDuelGameMode::OnPlayerJoining(AController& Player)
{
	// The team picks the end they start at, so it's set before the pawn spawns.
	if (ASweepSnipePlayerState* State = Player.GetPlayerState<ASweepSnipePlayerState>())
	{
		if (State->GetDuelSlot() == INDEX_NONE) // From another map they come with one.
		{
			// Whoever comes back goes on where they left off, if there's still room.
			const FMatchRecord::FPlayer* Back = Record ? Record->FindLeft(State->GetAccountId()) : nullptr;
			Back = Back && CountHumans(Back->Team) < GetMaxPlayers(0) ? Back : nullptr;
			if (State->GetTeam() == INDEX_NONE) // A bot comes for one.
			{
				State->SetTeam(Back ? Back->Team : PickTeam());
			}
			State->SetDuelSlot(Back ? Back->Slot : PickSlot());
		}
		UE_LOG(LogSweepSnipeDuel, Log, TEXT("%s joined team %d as slot %d"), *State->GetPlayerName(), State->GetTeam(), State->GetDuelSlot());
		State->ResetScores();
		if (Rules.GetPhase() == EDuelPhase::Playing)
		{
			SkipStartingPoint(Player);
		}
	}
}

void ASweepSnipeDuelGameMode::OnPlayerJoined(AController& Player)
{
	if (Record && IsHuman(&Player))
	{
		Record->Join(SlotOf(&Player), TeamOf(&Player), Player.GetPlayerState<ASweepSnipePlayerState>()->GetAccountId());
	}
	else if (Record)
	{
		UE_LOG(LogSweepSnipeDuel, Log, TEXT("A bot has come in: the match doesn't count"));
		Record.Reset(); // Only matches between people do.
	}
	CountTeams();
	UpdateKillsToWin();
	PublishState();
}

void ASweepSnipeDuelGameMode::Logout(AController* Exiting)
{
	const int32 Slot = SlotOf(Exiting);
	const int32 Team = TeamOf(Exiting);
	const bool bHuman = IsHuman(Exiting);
	const bool bWasLobby = Rules.GetPhase() == EDuelPhase::Lobby;
	if (ASweepSnipePlayerState* State = Exiting ? Exiting->GetPlayerState<ASweepSnipePlayerState>() : nullptr)
	{
		State->SetDuelSlot(INDEX_NONE);
		State->SetTeam(INDEX_NONE);
	}
	if (Slot != INDEX_NONE)
	{
		if (Record && Rules.GetWinner() == INDEX_NONE)
		{
			Record->Leave(Slot);
		}
		const TArray<AController*> Left = GetDuelists();
		if (!Left.ContainsByPredicate([Team](const AController* Duelist) { return TeamOf(Duelist) == Team; }))
		{
			EndRecord(Team);
		}
		// If everyone has to reconnect as the map changes, that isn't leaving.
		if (LeftRecord && bHuman && GetWorld()->NextURL.IsEmpty() && !Left.ContainsByPredicate([](const AController* Duelist) { return IsHuman(Duelist); }))
		{
			UE_LOG(LogSweepSnipeDuel, Log, TEXT("Everyone is gone: the match doesn't count"));
			LeftRecord.Reset();
		}
	}
	Super::Logout(Exiting);

	CountTeams();
	if (Rules.GetPhase() == EDuelPhase::Lobby && (bHuman || !bWasLobby))
	{
		EnterLobby(); // Even from the lobby: whoever is left was ready to play with someone else.
	}
	UpdateKillsToWin();
	PublishState();
}

bool ASweepSnipeDuelGameMode::IsStartFor(const APlayerStart& Start, const AController& Player) const
{
	const int32 Team = TeamOf(&Player);
	return Team == INDEX_NONE || Start.PlayerStartTag == FName(*FString::Printf(TEXT("Slot%d"), Team));
}

bool ASweepSnipeDuelGameMode::MaySpawn() const
{
	return Rules.GetPhase() == EDuelPhase::Countdown || Rules.GetPhase() == EDuelPhase::Playing;
}

bool ASweepSnipeDuelGameMode::IsEveryoneReady() const
{
	const TArray<AController*> Duelists = GetDuelists();
	return Rules.HasBothTeams() && !Duelists.ContainsByPredicate([](const AController* Duelist) { return !Duelist->GetPlayerState<ASweepSnipePlayerState>()->IsReady(); });
}

void ASweepSnipeDuelGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Recorder.Tick(*GetWorld());
	if (GetWorld()->IsInSeamlessTravel())
	{
		return;
	}
	if (LeftRecord && GetWorld()->GetTimeSeconds() >= LeftRecordTime)
	{
		SendRecord(*LeftRecord);
		LeftRecord.Reset();
	}
	UpdateKillsToWin();
	const EDuelPhase Before = Rules.GetPhase();
	Rules.Tick(DeltaSeconds);
	if (Before == EDuelPhase::Lobby)
	{
		if (IsEveryoneReady() && Rules.Start())
		{
			StartDuelists();
		}
		else
		{
			WatchIdlePlayers();
			WatchLonelyPlayer(DeltaSeconds);
		}
	}
	else if (Before == EDuelPhase::Countdown && Rules.GetPhase() == EDuelPhase::Playing)
	{
		BeginRecord();
	}
	else if (Rules.GetPhase() == EDuelPhase::Lobby)
	{
		EndRecord(INDEX_NONE); // Only now is a win final: until the result has shown, a blow that crossed the last one can undo it.
		EnterLobby();
	}
	if (Rules.GetPhase() != Before)
	{
		PublishState();
	}
}

void ASweepSnipeDuelGameMode::WatchIdlePlayers()
{
	APlayerController* Idle = nullptr;
	int32 NumIdle = 0;
	bool bSomeoneWaits = false;
	bool bSomeoneLoads = false;
	for (AController* Duelist : GetDuelists())
	{
		const ASweepSnipePlayerState* State = Duelist->GetPlayerState<ASweepSnipePlayerState>();
		if (State->IsChangingMap())
		{
			bSomeoneLoads = true; // Nobody's time starts before they've loaded it.
		}
		else if (!State->IsReady())
		{
			Idle = Cast<APlayerController>(Duelist);
			++NumIdle;
		}
		else if (!State->IsABot()) // Bots don't mind.
		{
			bSomeoneWaits = true;
		}
	}
	const float Before = Rules.GetPhaseTimeLeft();
	Rules.SetWaiting(Idle && NumIdle == 1 && bSomeoneWaits && !bSomeoneLoads && Rules.HasBothTeams());
	if (Rules.IsWaitOver())
	{
		UE_LOG(LogSweepSnipeDuel, Log, TEXT("%s kept the others waiting too long"), *Idle->PlayerState->GetPlayerName());
		Rules.SetWaiting(false);
		GameSession->KickPlayer(Idle, LOCTEXT("NotReady", "You were removed from the lobby for not getting ready."));
	}
	else if (Rules.GetPhaseTimeLeft() != Before)
	{
		PublishState(); // The time began or was called off.
	}
}

void ASweepSnipeDuelGameMode::WatchLonelyPlayer(float DeltaSeconds)
{
	const TArray<AController*> Duelists = GetDuelists();
	AloneSeconds = IsMatchmade() && Duelists.Num() == 1 ? AloneSeconds + DeltaSeconds : 0.f;
	const float Limit = USweepSnipeMatchSettings::Get().MatchmadeAloneSeconds;
	APlayerController* Lonely = Limit > 0.f && AloneSeconds >= Limit ? Cast<APlayerController>(Duelists[0]) : nullptr;
	if (Lonely)
	{
		AloneSeconds = 0.f;
		UE_LOG(LogSweepSnipeDuel, Log, TEXT("%s has no opponent any more"), *Lonely->PlayerState->GetPlayerName());
		GameSession->KickPlayer(Lonely, LOCTEXT("NoOpponent", "Your opponent isn't there any more. Search again to find another."));
	}
}

void ASweepSnipeDuelGameMode::OnPlayerKilled(ASweepSnipeCharacter* Victim, AController* Killer)
{
	if (!Victim)
	{
		return;
	}
	RecordDeath(*Victim);
	RespawnAfterDelay(*Victim);

	const AController* VictimController = Victim->GetController();
	const int32 VictimSlot = SlotOf(VictimController);
	const int32 KillerSlot = Killer && Killer != VictimController ? SlotOf(Killer) : INDEX_NONE;
	const int32 KillerTeam = KillerSlot != INDEX_NONE ? TeamOf(Killer) : INDEX_NONE;
	const int32 VictimTeam = TeamOf(VictimController);
	const bool bFriendly = KillerTeam != INDEX_NONE && KillerTeam == VictimTeam;
	const bool bAnswer = Victim->GetVitals()->GetDeathBlow().bAnswer;
	if (Rules.OnKill(KillerTeam, VictimTeam, bAnswer))
	{
		AController* Credited = KillerSlot != INDEX_NONE && !bFriendly ? Killer : nullptr;
		CountKill(*Victim, Credited);
		const TOptional<EAnnouncement> Special = AnnounceKill(*Victim, Credited, Rules.GetWinner() != INDEX_NONE);
		if (bFriendly)
		{
			Announce(FText::Format(LOCTEXT("FriendlyKill", "{0} killed their teammate {1}"), FText::FromString(Killer->PlayerState->GetPlayerName()),
				FText::FromString(VictimController->PlayerState->GetPlayerName())));
		}
		SweepSnipe::Replay::FKill Kill;
		Kill.Killer = KillerSlot;
		Kill.Victim = VictimSlot;
		Kill.Weapon = Victim->GetVitals()->GetDeathBlow().Weapon;
		Kill.Highlight = Special;
		Recorder.AddKill(*GetWorld(), Kill);
		if (Record)
		{
			const FDeathBlow& Blow = Victim->GetVitals()->GetDeathBlow();
			Record->OnKill(KillerSlot, VictimSlot, Blow.Weapon, Blow.Section == EDamageSection::Head);
			Record->Winner = Rules.GetWinner();
		}
		UE_LOG(LogSweepSnipeDuel, Log, TEXT("Slot %d killed slot %d: %d - %d"), KillerSlot, VictimSlot, Rules.GetScore(0), Rules.GetScore(1));
		PublishState();
	}
	// Outside play (a bullet still flying after the match ended) nothing counts.
}

void ASweepSnipeDuelGameMode::FinishRestartPlayer(AController* NewPlayer, const FRotator& StartRotation)
{
	Super::FinishRestartPlayer(NewPlayer, StartRotation);
	const APawn* Pawn = NewPlayer ? NewPlayer->GetPawn() : nullptr;
	if (USniperRifleComponent* Rifle = Pawn ? Pawn->FindComponentByClass<USniperRifleComponent>() : nullptr)
	{
		Rifle->OnShotAccepted.RemoveAll(this); // It may be a pawn they already had.
		Rifle->OnShotHit.RemoveAll(this);
		Rifle->OnShotAccepted.AddWeakLambda(this, [this, Slot = SlotOf(NewPlayer)](int32 ShotId)
		{
			if (Record && Rules.GetPhase() == EDuelPhase::Playing)
			{
				Record->OnShotFired(Slot, ShotId);
			}
		});
		Rifle->OnShotHit.AddWeakLambda(this, [this, Slot = SlotOf(NewPlayer)](int32 ShotId)
		{
			if (Record)
			{
				Record->OnShotHit(Slot, ShotId);
			}
		});
	}
}

void ASweepSnipeDuelGameMode::BeginRecord()
{
	const TArray<AController*> Duelists = GetDuelists();
	if (Duelists.ContainsByPredicate([](const AController* Duelist) { return Duelist->PlayerState->IsABot(); }))
	{
		return; // Only matches between people count.
	}
	Record.Emplace();
	Record->Id = FGuid::NewGuid();
	Record->Replay = Recorder.GetName();
	Record->Map = UWorld::RemovePIEPrefix(GetWorld()->GetMapName());
	Record->bRated = IsMatchmade();
	Record->KillsToWin = Rules.GetParams().KillsToWin;
	for (const AController* Duelist : Duelists)
	{
		Record->Join(SlotOf(Duelist), TeamOf(Duelist), Duelist->GetPlayerState<ASweepSnipePlayerState>()->GetAccountId());
	}
}

void ASweepSnipeDuelGameMode::EndRecord(int32 LeftTeam)
{
	if (!Record)
	{
		return;
	}
	FMatchRecord Result = MoveTemp(*Record);
	Record.Reset();
	for (const AController* Duelist : GetDuelists())
	{
		Duelist->GetPlayerState<ASweepSnipePlayerState>()->ClearRatingChange(); // The match before's may have come only during this one.
	}
	const ASweepSnipeGameState* State = GetGameState<ASweepSnipeGameState>();
	Result.Seconds = State ? FMath::RoundToInt(State->GetMatchSeconds()) : 0;
	if (Result.Winner != INDEX_NONE)
	{
		Result.EndedBy = EEndedBy::Score; // Whoever leaves now, it was won.
		SendRecord(Result);
	}
	else if (LeftTeam != INDEX_NONE)
	{
		Result.EndedBy = EEndedBy::Leaving;
		Result.Winner = 1 - LeftTeam;
		LeftRecord = MoveTemp(Result);
		LeftRecordTime = GetWorld()->GetTimeSeconds() + BothLeftSeconds;
	}
}

void ASweepSnipeDuelGameMode::SendRecord(const FMatchRecord& Finished) const
{
	OnMatchRecorded.Broadcast(Finished);
	const UGameInstance* GameInstance = GetGameInstance();
	UResultReporterSubsystem* Reporter = GameInstance ? GameInstance->GetSubsystem<UResultReporterSubsystem>() : nullptr;
	if (Reporter && Finished.HasAccounts())
	{
		Reporter->Add(Finished.ToJson());
	}
	UReplayUploaderSubsystem* Uploader = GameInstance ? GameInstance->GetSubsystem<UReplayUploaderSubsystem>() : nullptr;
	if (Uploader && Uploader->IsEnabled() && Finished.HasAccounts() && !Finished.Replay.IsEmpty())
	{
		Uploader->Add(Finished.Id, Finished.Replay);
	}
}

void ASweepSnipeDuelGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	Recorder.Finish(*GetWorld());
	if (LeftRecord)
	{
		SendRecord(*LeftRecord);
		LeftRecord.Reset();
	}
	Super::EndPlay(Reason);
}

void ASweepSnipeDuelGameMode::StartDuelists()
{
	ClearLevel();
	AItemPickup::RestoreAll(*GetWorld());
	StartOver();
	for (AController* Controller : GetDuelists())
	{
		Controller->GetPlayerState<ASweepSnipePlayerState>()->ClearRatingChange(); // They've seen it.
		RestartPlayer(Controller);
	}
	StartReplay();
}

void ASweepSnipeDuelGameMode::StartReplay()
{
	const UGameInstance* GameInstance = GetGameInstance();
	UReplayUploaderSubsystem* Uploader = GameInstance ? GameInstance->GetSubsystem<UReplayUploaderSubsystem>() : nullptr;
	const bool bCounts = Uploader && Uploader->IsEnabled() && !GetDuelists().ContainsByPredicate([](const AController* Duelist)
	{
		return Duelist->PlayerState->IsABot() || Duelist->GetPlayerState<ASweepSnipePlayerState>()->GetAccountId().IsEmpty();
	});
	Recorder.Start(*GetWorld(), bCounts ? Uploader->BeginReplay() : FString());
}

void ASweepSnipeDuelGameMode::EnterLobby()
{
	Recorder.Stop(*GetWorld());
	ClearLevel();
	ResetScores();
	UnreadyEveryone();
}

void ASweepSnipeDuelGameMode::UnreadyEveryone()
{
	for (const AController* Duelist : GetDuelists())
	{
		Duelist->GetPlayerState<ASweepSnipePlayerState>()->SetReady(false);
	}
}

void ASweepSnipeDuelGameMode::ClearLevel()
{
	AStickyGrenade::RemoveAll(*GetWorld());
	ARocket::RemoveAll(*GetWorld());
	for (AController* Controller : GetDuelists())
	{
		if (APawn* Pawn = Controller->GetPawn())
		{
			Controller->UnPossess();
			Pawn->Destroy();
		}
	}
}

void ASweepSnipeDuelGameMode::PublishState()
{
	UE_LOG(LogSweepSnipeDuel, Log, TEXT("Phase %s, score %d - %d"), PhaseName(Rules.GetPhase()), Rules.GetScore(0), Rules.GetScore(1));
	if (ASweepSnipeGameState* State = GetGameState<ASweepSnipeGameState>())
	{
		if (Rules.GetPhase() == EDuelPhase::MatchOver)
		{
			const int32 Winner = Rules.GetWinner();
			FDuelResult Result;
			Result.WinnerTeam = int8(Winner);
			Result.WinnerKills = Rules.GetScore(Winner);
			Result.LoserKills = Rules.GetScore(1 - Winner);
			const TArray<const ASweepSnipePlayerState*> Winners = State->GetTeamPlayers(Winner);
			const TArray<const ASweepSnipePlayerState*> Losers = State->GetTeamPlayers(1 - Winner);
			if (Winners.Num() == 1 && Losers.Num() == 1)
			{
				Result.Winner = Winners[0]->GetPlayerName();
				Result.Loser = Losers[0]->GetPlayerName();
			}
			State->SetLastResult(Result);
		}
		else if (Rules.GetPhase() != EDuelPhase::Lobby)
		{
			State->SetLastResult(FDuelResult()); // Another match, or this one goes on after all.
		}
		State->SetDuelState({ Rules.GetPhase(), Rules.GetPhaseTimeLeft(), Rules.GetParams().KillsToWin, Rules.GetWinner(), { Rules.GetScore(0), Rules.GetScore(1) } });
	}
}

#undef LOCTEXT_NAMESPACE

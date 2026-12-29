// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeDuelGameMode.h"
#include "Combat/VitalsComponent.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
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
	 * Both players dropping out within this many seconds is more likely our network than them. Short, as someone whose
	 * opponent has left may well leave next, which mustn't undo their win.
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

void ASweepSnipeDuelGameMode::InitGameState()
{
	Super::InitGameState();
	Rules = FDuelRules(ParamsFromSettings());
	PublishState();
}

int32 ASweepSnipeDuelGameMode::SlotOf(const AController* Controller)
{
	const ASweepSnipePlayerState* State = Controller ? Controller->GetPlayerState<ASweepSnipePlayerState>() : nullptr;
	return State ? State->GetDuelSlot() : INDEX_NONE;
}

TArray<AController*> ASweepSnipeDuelGameMode::GetDuelists() const
{
	TArray<AController*> Duelists = GetPlayers();
	Duelists.RemoveAll([](const AController* Player) { return SlotOf(Player) == INDEX_NONE; });
	return Duelists;
}

void ASweepSnipeDuelGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	// A bot gives up its place.
	const int32 Humans = GetDuelists().FilterByPredicate([](const AController* Player) { return !Player->PlayerState->IsABot(); }).Num();
	if (ErrorMessage.IsEmpty() && Humans >= 2)
	{
		ErrorMessage = TEXT("This duel already has two players.");
	}
}

void ASweepSnipeDuelGameMode::OnPlayerJoining(AController& Player)
{
	// The slot picks the end they start at, so it's set before the pawn spawns.
	if (ASweepSnipePlayerState* State = Player.GetPlayerState<ASweepSnipePlayerState>())
	{
		if (State->GetDuelSlot() == INDEX_NONE) // From another map they come with one.
		{
			const bool bFirstTaken = GetDuelists().ContainsByPredicate([](const AController* Duelist) { return SlotOf(Duelist) == 0; });
			State->SetDuelSlot(bFirstTaken ? 1 : 0);
		}
		UE_LOG(LogSweepSnipeDuel, Log, TEXT("%s joined as slot %d"), *State->GetPlayerName(), State->GetDuelSlot());
		State->ResetScores();
	}
}

void ASweepSnipeDuelGameMode::OnPlayerJoined(AController& Player)
{
	Rules.SetPlayerCount(GetDuelists().Num());
	PublishState();
}

void ASweepSnipeDuelGameMode::Logout(AController* Exiting)
{
	if (SlotOf(Exiting) != INDEX_NONE)
	{
		// If everyone has to reconnect as the map changes, that isn't leaving.
		if (LeftRecord && !Exiting->PlayerState->IsABot() && GetWorld()->NextURL.IsEmpty())
		{
			UE_LOG(LogSweepSnipeDuel, Log, TEXT("Both players are gone: the match doesn't count"));
			LeftRecord.Reset();
		}
		EndRecord(Exiting);
	}
	if (ASweepSnipePlayerState* State = Exiting ? Exiting->GetPlayerState<ASweepSnipePlayerState>() : nullptr)
	{
		State->SetDuelSlot(INDEX_NONE);
	}
	Super::Logout(Exiting);

	Rules.SetPlayerCount(GetDuelists().Num());
	EnterLobby(); // Even from the lobby: whoever is left was ready to play someone else.
	PublishState();
}

bool ASweepSnipeDuelGameMode::IsStartFor(const APlayerStart& Start, const AController& Player) const
{
	const int32 Slot = SlotOf(&Player);
	return Slot == INDEX_NONE || Start.PlayerStartTag == FName(*FString::Printf(TEXT("Slot%d"), Slot));
}

bool ASweepSnipeDuelGameMode::MaySpawn() const
{
	return Rules.GetPhase() == EDuelPhase::Countdown || Rules.GetPhase() == EDuelPhase::Playing;
}

bool ASweepSnipeDuelGameMode::IsEveryoneReady() const
{
	const TArray<AController*> Duelists = GetDuelists();
	return Duelists.Num() == 2 && !Duelists.ContainsByPredicate([](const AController* Duelist) { return !Duelist->GetPlayerState<ASweepSnipePlayerState>()->IsReady(); });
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
		EndRecord(nullptr); // Only now is a win final: until the result has shown, a blow that crossed the last one can undo it.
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
	bool bSomeoneWaits = false;
	for (AController* Duelist : GetDuelists())
	{
		const ASweepSnipePlayerState* State = Duelist->GetPlayerState<ASweepSnipePlayerState>();
		if (State->IsChangingMap())
		{
			continue; // Their time starts once they've loaded it.
		}
		if (!State->IsReady())
		{
			Idle = Cast<APlayerController>(Duelist);
		}
		else if (!State->IsABot()) // Bots don't mind.
		{
			bSomeoneWaits = true;
		}
	}
	const float Before = Rules.GetPhaseTimeLeft();
	Rules.SetWaiting(Idle && bSomeoneWaits);
	if (Rules.IsWaitOver())
	{
		UE_LOG(LogSweepSnipeDuel, Log, TEXT("%s kept the other player waiting too long"), *Idle->PlayerState->GetPlayerName());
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
	const bool bAnswer = Victim->GetVitals()->GetDeathBlow().bAnswer;
	if (Rules.OnKill(KillerSlot, VictimSlot, bAnswer))
	{
		CountKill(*Victim, KillerSlot != INDEX_NONE ? Killer : nullptr);
		const TOptional<EAnnouncement> Special = AnnounceKill(*Victim, KillerSlot != INDEX_NONE ? Killer : nullptr, Rules.GetWinner() != INDEX_NONE);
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
		Record->Players[SlotOf(Duelist)].AccountId = Duelist->GetPlayerState<ASweepSnipePlayerState>()->GetAccountId();
	}
}

void ASweepSnipeDuelGameMode::EndRecord(const AController* Leaver)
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
	else if (Leaver)
	{
		Result.EndedBy = EEndedBy::Leaving;
		Result.Winner = 1 - SlotOf(Leaver);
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
	for (const AController* Duelist : GetDuelists())
	{
		Duelist->PlayerState->SetScore(float(Rules.GetScore(SlotOf(Duelist))));
	}
	if (ASweepSnipeGameState* State = GetGameState<ASweepSnipeGameState>())
	{
		if (Rules.GetPhase() == EDuelPhase::MatchOver)
		{
			FDuelResult Result;
			for (const AController* Duelist : GetDuelists())
			{
				const int32 Slot = SlotOf(Duelist);
				const bool bWon = Slot == Rules.GetWinner();
				(bWon ? Result.Winner : Result.Loser) = Duelist->PlayerState->GetPlayerName();
				(bWon ? Result.WinnerKills : Result.LoserKills) = Rules.GetScore(Slot);
			}
			State->SetLastResult(Result);
		}
		else if (Rules.GetPhase() != EDuelPhase::Lobby)
		{
			State->SetLastResult(FDuelResult()); // Another match, or this one goes on after all.
		}
		State->SetDuelState({ Rules.GetPhase(), Rules.GetPhaseTimeLeft(), Rules.GetParams().KillsToWin, Rules.GetWinner() });
	}
}

#undef LOCTEXT_NAMESPACE

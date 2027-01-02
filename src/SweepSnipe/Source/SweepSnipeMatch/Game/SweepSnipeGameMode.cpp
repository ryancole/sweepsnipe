// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeGameMode.h"
#include "Bot/BotMath.h"
#include "Bot/BotNavigationSubsystem.h"
#include "Bot/SweepSnipeBotController.h"
#include "Combat/VitalsComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/AnnouncerRules.h"
#include "Game/PlayerPass.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Online/CrashReports.h"
#include "Online/MatchEncryption.h"
#include "Online/ReplayUploader.h"
#include "Online/ResultReporter.h"
#include "Player/SweepSnipeCharacter.h"
#include "Player/SweepSnipePlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Replay/SweepSnipeReplayController.h"
#include "Settings/SweepSnipeMatchSettings.h"
#include "Settings/SweepSnipeSettings.h"
#include "TimerManager.h"
#include "UI/SweepSnipeHUD.h"

#define LOCTEXT_NAMESPACE "SweepSnipeGame"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeGame, Log, All);

namespace
{
	/** How long a server is empty before it says so. */
	constexpr float SayEmptySeconds = 3.f;
	/** PlayerStarts with this tag are respawn points; the others are starting points. */
	const FName RespawnTag(TEXT("Respawn"));

	/** How often to note where players are. At a run that's 1.5 m. */
	constexpr double PresenceInterval = 0.25;

	/** Between teammates who start a match side by side. */
	constexpr double BesideCm = 160.0;
	/** How much higher or lower than the starting point they may stand. */
	constexpr double BesideStepCm = 60.0;

	/** Before looking again for somewhere to spawn, when everything is taken. */
	constexpr float NoRoomRetrySeconds = 0.25f;

	/**
	 * Who hosted before the map changed, for when everyone has to reconnect, in whatever order: the engine doesn't travel
	 * seamlessly in the editor, or once a server has been up for two days. Outlives the world.
	 */
	FString HostToWelcome;
	/** How the last match ended, for the lobby on the next map. Outlives the world. */
	FDuelResult ResultToKeep;

	/** The account a joining player has proof of, or empty. */
	FString AccountIn(const FString& Options)
	{
		return SweepSnipe::PlayerPass::Check(UGameplayStatics::ParseOption(Options, SweepSnipe::PlayerPass::Option), SweepSnipe::PlayerPass::GetKey());
	}

	/** Names a player across a reconnect. */
	FString KeyOf(const ASweepSnipePlayerState& Player)
	{
		if (!Player.GetAccountId().IsEmpty())
		{
			return Player.GetAccountId();
		}
		return Player.GetUniqueId().IsValid() ? Player.GetUniqueId().ToString() : Player.GetPlayerName();
	}

	SweepSnipe::FSpawnPlayer SpawnPlayerOf(const AController& Controller)
	{
		const ASweepSnipePlayerState* State = Controller.GetPlayerState<ASweepSnipePlayerState>();
		return { Controller.GetUniqueID(), State ? State->GetTeam() : INDEX_NONE };
	}

	FText JoinedMessage(const AController& Player)
	{
		return FText::Format(LOCTEXT("Joined", "{0} has joined the match"), FText::FromString(Player.PlayerState->GetPlayerName()));
	}

	FText LeftMessage(const AController& Player)
	{
		return FText::Format(LOCTEXT("Left", "{0} has left the match"), FText::FromString(Player.PlayerState->GetPlayerName()));
	}

	FAutoConsoleCommandWithWorldAndArgs BotsCommand(
		TEXT("ss.Bots"),
		TEXT("ss.Bots <count> [Easy|Normal|Hard]: how many bots to keep in the match, or by team, as in 1v3. Only where the match runs."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ASweepSnipeGameMode* GameMode = World ? World->GetAuthGameMode<ASweepSnipeGameMode>() : nullptr;
			if (!GameMode || Args.IsEmpty() || !FChar::IsDigit(Args[0][0]))
			{
				UE_LOG(LogSweepSnipeGame, Display, TEXT("ss.Bots <count> [Easy|Normal|Hard], on the server"));
				return;
			}
			EBotDifficulty Difficulty = GameMode->GetBotDifficulty();
			if (Args.Num() > 1 && !SweepSnipe::Bots::ParseDifficulty(Args[1], Difficulty))
			{
				UE_LOG(LogSweepSnipeGame, Display, TEXT("Unknown difficulty '%s'"), *Args[1]);
				return;
			}
			GameMode->SetBots(Args[0], Difficulty);
		}));
}

ASweepSnipeGameMode::ASweepSnipeGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	bUseSeamlessTravel = true;
	DefaultPawnClass = ASweepSnipeCharacter::StaticClass();
	PlayerControllerClass = ASweepSnipePlayerController::StaticClass();
	HUDClass = ASweepSnipeHUD::StaticClass();
	GameStateClass = ASweepSnipeGameState::StaticClass();
	PlayerStateClass = ASweepSnipePlayerState::StaticClass();
	ReplaySpectatorPlayerControllerClass = ASweepSnipeReplayController::StaticClass();
}

void ASweepSnipeGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	SpawnRandom.GenerateNewSeed();
	SweepSnipe::MatchEncryption::Start();
	MatchedPlayers = SweepSnipe::FMatchedPlayers::FromEnvironment();
	FParse::Value(FCommandLine::Get(), TEXT("EmptyExitSeconds="), EmptyExitSeconds);
	const FString Difficulty = UGameplayStatics::ParseOption(Options, TEXT("BotDifficulty"));
	if (!Difficulty.IsEmpty() && !SweepSnipe::Bots::ParseDifficulty(Difficulty, BotDifficulty))
	{
		UE_LOG(LogSweepSnipeGame, Warning, TEXT("Unknown BotDifficulty '%s'"), *Difficulty);
	}
	SetBots(UGameplayStatics::ParseOption(Options, TEXT("Bots")), BotDifficulty);
}

void ASweepSnipeGameMode::InitGameState()
{
	Super::InitGameState();
	if (ASweepSnipeGameState* State = GetGameState<ASweepSnipeGameState>())
	{
		State->SetMatchmade(IsMatchmade());
		State->SetLastResult(ResultToKeep);
		ResultToKeep = FDuelResult();
		State->OnMapRequested.BindUObject(this, &ASweepSnipeGameMode::ChangeMap);
		State->OnBotsRequested.BindUObject(this, &ASweepSnipeGameMode::SetTeamBots);
		State->OnBotDifficultyRequested.BindUObject(this, &ASweepSnipeGameMode::SetBotDifficulty);
	}
	if (UResultReporterSubsystem* Service = GetGameInstance()->GetSubsystem<UResultReporterSubsystem>())
	{
		Service->OnRating.AddUObject(this, &ASweepSnipeGameMode::SetRating);
		Service->OnRatingsChanged.AddUObject(this, &ASweepSnipeGameMode::AskRatings);
	}
}

void ASweepSnipeGameMode::AskRatings()
{
	UResultReporterSubsystem* Service = GetGameInstance()->GetSubsystem<UResultReporterSubsystem>();
	for (const AController* Player : GetPlayers())
	{
		const ASweepSnipePlayerState* State = Player->GetPlayerState<ASweepSnipePlayerState>();
		if (Service && State && !State->GetAccountId().IsEmpty())
		{
			Service->AskRating(State->GetAccountId());
		}
	}
}

void ASweepSnipeGameMode::SetRating(const FString& Account, int32 Rating)
{
	for (const AController* Player : GetPlayers())
	{
		ASweepSnipePlayerState* State = Player->GetPlayerState<ASweepSnipePlayerState>();
		if (State && !Account.IsEmpty() && State->GetAccountId() == Account)
		{
			State->SetRating(Rating);
		}
	}
}

void ASweepSnipeGameMode::ChangeMap(const FPlayableMap& Map)
{
	// The engine can end up on the wrong map if a client is sent to another while it's still loading one.
	if (GetWorld()->IsInSeamlessTravel() || GetPlayers().ContainsByPredicate([](const AController* Player)
	{
		const ASweepSnipePlayerState* State = Player->GetPlayerState<ASweepSnipePlayerState>();
		return State && State->IsChangingMap();
	}))
	{
		UE_LOG(LogSweepSnipeGame, Log, TEXT("Not changing map: someone is still loading this one"));
		return;
	}
	HostToWelcome.Reset();
	for (AController* Player : GetPlayers())
	{
		if (ASweepSnipeBotController* Bot = Cast<ASweepSnipeBotController>(Player))
		{
			RemoveBot(*Bot); // The new map gets its own, once they can find their way around it.
			continue;
		}
		const ASweepSnipePlayerState* State = Player->GetPlayerState<ASweepSnipePlayerState>();
		if (State && State->IsHost())
		{
			HostToWelcome = KeyOf(*State);
		}
	}
	const ASweepSnipeGameState* Match = GetGameState<ASweepSnipeGameState>();
	ResultToKeep = Match ? Match->GetLastResult() : FDuelResult();
	GetWorld()->ServerTravel(Map.Map.GetLongPackageName() + GetTravelOptions());
	if (!GetWorld()->IsInSeamlessTravel())
	{
		return;
	}
	HostToWelcome.Reset(); // Nobody reconnects.
	for (const AController* Player : GetPlayers())
	{
		if (ASweepSnipePlayerState* State = Player->GetPlayerState<ASweepSnipePlayerState>())
		{
			State->SetReady(false); // They were for the other map.
			State->SetChangingMap(true);
		}
	}
}

FString ASweepSnipeGameMode::GetTravelOptions() const
{
	const FString Bots = FString::JoinBy(WantedBots, TEXT("v"), [](int32 Count) { return FString::FromInt(Count); });
	return FString::Printf(TEXT("?Bots=%s?BotDifficulty=%s"), *Bots, *StaticEnum<EBotDifficulty>()->GetNameStringByValue(int64(BotDifficulty)));
}

void ASweepSnipeGameMode::HandleSeamlessTravelPlayer(AController*& Player)
{
	if (Player)
	{
		OnPlayerJoining(*Player);
	}
	Super::HandleSeamlessTravelPlayer(Player); // Replaces it.
	if (Player && !Player->IsActorBeingDestroyed() && Player->PlayerState)
	{
		UE_LOG(LogSweepSnipeGame, Log, TEXT("%s has loaded %s"), *Player->PlayerState->GetPlayerName(), *GetWorld()->GetMapName());
		OnPlayerJoined(*Player);
	}
}

void ASweepSnipeGameMode::WelcomeHost(ASweepSnipePlayerState& Newcomer)
{
	if (IsMatchmade())
	{
		return;
	}
	const bool bReturning = !HostToWelcome.IsEmpty() && KeyOf(Newcomer) == HostToWelcome;
	ASweepSnipePlayerState* Host = nullptr;
	for (const AController* Player : GetPlayers())
	{
		ASweepSnipePlayerState* State = Player->GetPlayerState<ASweepSnipePlayerState>();
		if (State && State->IsHost())
		{
			Host = State;
		}
	}
	if (Host && !bReturning)
	{
		return;
	}
	if (Host)
	{
		Host->SetHost(false);
	}
	Newcomer.SetHost(true);
	if (bReturning)
	{
		HostToWelcome.Reset();
	}
}

/** Straight to the output, as Shipping builds don't log. */
static void TellMatchService(const char* What)
{
	printf("SWEEPSNIPE %s\n", What);
	fflush(stdout);
}

void ASweepSnipeGameMode::StartPlay()
{
	Super::StartPlay();
	if (IsRunningDedicatedServer())
	{
		TellMatchService("READY"); // It waits for this.
		SweepSnipe::CrashIfAskedTo(TEXT("Ready"));
	}
}

void ASweepSnipeGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (ErrorMessage.IsEmpty() && SweepSnipe::PlayerPass::IsRequired() && AccountIn(Options).IsEmpty())
	{
		UE_LOG(LogSweepSnipeGame, Log, TEXT("Refused %s: no valid pass"), *Address);
		ErrorMessage = TEXT("This match needs to know who you are. Sign in to Steam and join with the match's code.");
	}
	if (ErrorMessage.IsEmpty() && !MatchedPlayers.MayJoin(AccountIn(Options)))
	{
		UE_LOG(LogSweepSnipeGame, Log, TEXT("Refused %s: not one of the players this match is for"), *Address);
		ErrorMessage = TEXT("This match is between two other players.");
	}
}

APlayerController* ASweepSnipeGameMode::Login(UPlayer* NewPlayer, ENetRole InRemoteRole, const FString& Portal, const FString& Options, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	if (SweepSnipe::PlayerPass::IsRequired() && !SweepSnipe::MatchEncryption::IsFrom(NewPlayer, AccountIn(Options)))
	{
		UE_LOG(LogSweepSnipeGame, Log, TEXT("Refused a player: the pass isn't for the account whose key they use"));
		ErrorMessage = TEXT("This match couldn't confirm who you are. Join again with the match's code.");
		return nullptr;
	}
	return Super::Login(NewPlayer, InRemoteRole, Portal, Options, UniqueId, ErrorMessage);
}

FString ASweepSnipeGameMode::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal)
{
	const FString Error = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);
	if (ASweepSnipePlayerState* State = NewPlayerController->GetPlayerState<ASweepSnipePlayerState>())
	{
		State->SetAccountId(AccountIn(Options));
		UE_LOG(LogSweepSnipeGame, Log, TEXT("%s's account: %s"), *State->GetPlayerName(), State->GetAccountId().IsEmpty() ? TEXT("none") : *State->GetAccountId());
	}
	return Error;
}

void ASweepSnipeGameMode::PostLogin(APlayerController* NewPlayer)
{
	if (NewPlayer)
	{
		OnPlayerJoining(*NewPlayer);
	}
	UpdateBots(false); // The newcomer counts already, on the team they've got, so this frees a place for them.
	Super::PostLogin(NewPlayer);
	if (NewPlayer)
	{
		OnPlayerJoined(*NewPlayer);
		if (ASweepSnipePlayerState* State = NewPlayer->GetPlayerState<ASweepSnipePlayerState>())
		{
			WelcomeHost(*State);
			State->SetChangingMap(!NewPlayer->HasClientLoadedCurrentWorld()); // They came in while the map was changing.
		}
		if (NewPlayer->PlayerState)
		{
			Announce(JoinedMessage(*NewPlayer));
		}
		AskRatings(); // Those already known aren't asked for again.
	}
}

void ASweepSnipeGameMode::Announce(const FText& Message)
{
	if (ASweepSnipeGameState* State = GetGameState<ASweepSnipeGameState>())
	{
		State->Multicast_ServerMessage(Message);
	}
}

void ASweepSnipeGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetWorld()->IsInSeamlessTravel())
	{
		return; // On the way to another map, through an empty level.
	}
	UpdateBots(true);
	ExitWhenEmpty(DeltaSeconds);
	if (GetWorld()->GetTimeSeconds() >= NextPresenceTime)
	{
		NextPresenceTime = GetWorld()->GetTimeSeconds() + PresenceInterval;
		RecordPresence();
	}
}

void ASweepSnipeGameMode::ExitWhenEmpty(float DeltaSeconds)
{
	if (!IsRunningDedicatedServer())
	{
		return;
	}
	// Counts connections too, so someone still loading the level keeps the server up. So does a result or replay that's still to be
	// sent: the service may delete an empty server at once.
	const UResultReporterSubsystem* Reporter = GetGameInstance()->GetSubsystem<UResultReporterSubsystem>();
	const UReplayUploaderSubsystem* Uploader = GetGameInstance()->GetSubsystem<UReplayUploaderSubsystem>();
	const UNetDriver* Driver = GetWorld()->GetNetDriver();
	EmptySeconds = GetNumPlayers() > 0 || (Reporter && Reporter->IsBusy()) || (Uploader && Uploader->IsBusy()) || (Driver && !Driver->ClientConnections.IsEmpty()) ? 0.f : EmptySeconds + DeltaSeconds;
	// While it's empty, the service may end it to start another for the same host. Not at once: everyone may have to reconnect after a map change.
	const bool bEmpty = EmptySeconds >= SayEmptySeconds;
	if ((bEmpty || EmptySeconds == 0.f) && SaidEmpty != bEmpty)
	{
		SaidEmpty = bEmpty;
		TellMatchService(bEmpty ? "EMPTY" : "OCCUPIED");
	}
	if (EmptyExitSeconds > 0.f && EmptySeconds >= EmptyExitSeconds && !IsEngineExitRequested())
	{
		UE_LOG(LogSweepSnipeGame, Log, TEXT("Empty for %.0f s: exiting"), EmptySeconds);
		RequestEngineExit(TEXT("Match empty"));
	}
}

TArray<AController*> ASweepSnipeGameMode::GetPlayers() const
{
	TArray<AController*> Players;
	for (FConstControllerIterator It = GetWorld()->GetControllerIterator(); It; ++It)
	{
		AController* Controller = It->Get();
		if (Controller && Controller->PlayerState && !Controller->IsActorBeingDestroyed())
		{
			Players.Add(Controller);
		}
	}
	return Players;
}

void ASweepSnipeGameMode::FinishRestartPlayer(AController* NewPlayer, const FRotator& StartRotation)
{
	Super::FinishRestartPlayer(NewPlayer, StartRotation);
	ASweepSnipeCharacter* Character = NewPlayer ? Cast<ASweepSnipeCharacter>(NewPlayer->GetPawn()) : nullptr;
	if (Character)
	{
		Character->GetVitals()->OnDeath.RemoveAll(this); // It may be a pawn they already had.
		Character->GetVitals()->OnDeath.AddWeakLambda(this, [this, Victim = TWeakObjectPtr<ASweepSnipeCharacter>(Character)](AController* Killer)
		{
			OnPlayerKilled(Victim.Get(), Killer);
		});
	}
}

void ASweepSnipeGameMode::OnPlayerKilled(ASweepSnipeCharacter* Victim, AController* Killer)
{
	if (Victim)
	{
		CountKill(*Victim, Killer);
		AnnounceKill(*Victim, Killer);
		RecordDeath(*Victim);
		RespawnAfterDelay(*Victim);
	}
}

void ASweepSnipeGameMode::CountKill(const ASweepSnipeCharacter& Victim, const AController* Killer)
{
	ASweepSnipePlayerState::CountKill(Victim.GetController(), Killer, Victim.GetVitals()->GetAttackers());
}

TOptional<EAnnouncement> ASweepSnipeGameMode::AnnounceKill(const ASweepSnipeCharacter& Victim, AController* Killer, bool bWonMatch)
{
	const AController* VictimController = Victim.GetController();
	Streaks.Remove(VictimController);
	if (!Killer || Killer == VictimController)
	{
		return {};
	}
	const FDeathBlow& Blow = Victim.GetVitals()->GetDeathBlow();
	SweepSnipe::FKillFacts Kill;
	Kill.Weapon = Blow.Weapon;
	Kill.bHead = Blow.Section == EDamageSection::Head;
	Kill.bNoScope = Blow.bNoScope;
	Kill.bFromBehind = Blow.bFromBehind;
	Kill.bStuck = Blow.bStuck;
	Kill.Metres = Blow.Killer ? FVector::Dist(Blow.Killer->GetActorLocation(), Victim.GetActorLocation()) / 100.f : 0.f;
	Kill.Streak = ++Streaks.FindOrAdd(Killer);
	const TOptional<EAnnouncement> What = SweepSnipe::PickAnnouncement(Kill, SweepSnipe::FAnnouncerParams::FromSettings(USweepSnipeMatchSettings::Get()));
	ASweepSnipePlayerController* Player = Cast<ASweepSnipePlayerController>(Killer); // Bots don't listen.
	if (What && Player && !bWonMatch)
	{
		UE_LOG(LogSweepSnipeGame, Log, TEXT("Announcer to %s: %s"), *GetNameSafe(Player->PlayerState), *UEnum::GetValueAsString(*What));
		Player->Client_Announce(*What);
	}
	// A bot's too: a replay can be watched through its eyes.
	if (ASweepSnipePlayerState* State = What && !bWonMatch ? Killer->GetPlayerState<ASweepSnipePlayerState>() : nullptr)
	{
		State->RecordAnnouncement(*What);
	}
	return What;
}

void ASweepSnipeGameMode::ResetScores()
{
	for (const AController* Player : GetPlayers())
	{
		if (ASweepSnipePlayerState* State = Player->GetPlayerState<ASweepSnipePlayerState>())
		{
			State->ResetScores();
		}
	}
}

void ASweepSnipeGameMode::RespawnAfterDelay(ASweepSnipeCharacter& Victim)
{
	TWeakObjectPtr<ASweepSnipeCharacter> WeakVictim(&Victim);
	TWeakObjectPtr<AController> WeakController(Victim.GetController());
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, WeakVictim, WeakController]()
	{
		// Without the body, a new match has already brought them back.
		ASweepSnipeCharacter* Dead = WeakVictim.Get();
		if (!Dead || !MaySpawn())
		{
			return;
		}
		Dead->Destroy();
		if (AController* Controller = WeakController.Get())
		{
			RestartPlayer(Controller);
		}
	}), USweepSnipeSettings::Get().RespawnSeconds, false);
}

// ---------------------------------------------------------------------------------------------------------------------
// Where to spawn

void ASweepSnipeGameMode::Logout(AController* Exiting)
{
	if (Exiting)
	{
		SpawnHistory.Forget(Exiting->GetUniqueID());
		Entered.Remove(Exiting);
		Streaks.Remove(Exiting);
		if (Exiting->PlayerState)
		{
			Announce(LeftMessage(*Exiting));
		}
		ASweepSnipePlayerState* Left = Exiting->GetPlayerState<ASweepSnipePlayerState>();
		if (Left && Left->IsHost())
		{
			Left->SetHost(false);
			for (const AController* Player : GetPlayers())
			{
				ASweepSnipePlayerState* State = Player->GetPlayerState<ASweepSnipePlayerState>();
				if (State && State != Left && !State->IsABot())
				{
					State->SetHost(true);
					break;
				}
			}
		}
	}
	Super::Logout(Exiting);
}

void ASweepSnipeGameMode::RecordPresence()
{
	const double Now = GetWorld()->GetTimeSeconds();
	SpawnHistory.Prune(Now, SweepSnipe::FSpawnParams::FromSettings(USweepSnipeMatchSettings::Get()));
	for (const AController* Player : GetPlayers())
	{
		const ASweepSnipeCharacter* Character = Cast<ASweepSnipeCharacter>(Player->GetPawn());
		if (Character && !Character->GetVitals()->IsDead())
		{
			SpawnHistory.AddPresence(SpawnPlayerOf(*Player), Character->GetActorLocation(), Now);
		}
	}
}

void ASweepSnipeGameMode::RecordDeath(const ASweepSnipeCharacter& Victim)
{
	if (const AController* Controller = Victim.GetController())
	{
		SpawnHistory.AddDeath(SpawnPlayerOf(*Controller), Victim.GetActorLocation(), GetWorld()->GetTimeSeconds());
	}
}

void ASweepSnipeGameMode::StartOver()
{
	SpawnHistory.Reset();
	Entered.Reset();
	Streaks.Reset();
}

bool ASweepSnipeGameMode::IsSpotFree(const FVector& Location, const AActor* Ignored) const
{
	// A little smaller than a player, so touching the ground or a wall beside it is fine.
	const UCapsuleComponent* Capsule = GetDefault<ASweepSnipeCharacter>()->GetCapsuleComponent();
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Capsule->GetUnscaledCapsuleRadius() * 0.9f, Capsule->GetUnscaledCapsuleHalfHeight() * 0.8f);
	FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, Location, FQuat::Identity, Objects, Shape, FCollisionQueryParams(SCENE_QUERY_STAT(SweepSnipeSpawn), false, Ignored));
	return !Overlaps.ContainsByPredicate([](const FOverlapResult& Overlap)
	{
		// Pickups, grenades and the like can be walked through.
		const UPrimitiveComponent* Component = Overlap.GetComponent();
		return Component && Component->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block;
	});
}

bool ASweepSnipeGameMode::IsStartFree(const APlayerStart& Start) const
{
	return IsSpotFree(Start.GetActorLocation(), &Start);
}

bool ASweepSnipeGameMode::FindSpotBesideStart(const AController& Player, FTransform& OutTransform) const
{
	if (GetNumTeams() == 0)
	{
		return false;
	}
	TArray<const APlayerStart*> Own;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		if (It->PlayerStartTag != RespawnTag && IsStartFor(**It, Player))
		{
			if (IsStartFree(**It))
			{
				return false;
			}
			Own.Add(*It);
		}
	}
	const UCapsuleComponent* Capsule = GetDefault<ASweepSnipeCharacter>()->GetCapsuleComponent();
	const double HalfHeight = Capsule->GetUnscaledCapsuleHalfHeight();
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(SweepSnipeSpawnBeside), false);
	FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	Solid.AddObjectTypesToQuery(ECC_WorldDynamic);
	// Beside it first, then in front and behind.
	const FVector2D Places[] = { { 0, 1 }, { 0, -1 }, { 0, 2 }, { 0, -2 }, { 1, 0 }, { -1, 0 }, { -1, 1 }, { -1, -1 }, { 1, 1 }, { 1, -1 }, { 2, 0 }, { -2, 0 }, { 0, 3 }, { 0, -3 } };
	for (const APlayerStart* Start : Own)
	{
		const FRotator Facing(0.0, Start->GetActorRotation().Yaw, 0.0);
		const FVector From = Start->GetActorLocation();
		for (const FVector2D& Place : Places)
		{
			const FVector Level = From + Facing.RotateVector(FVector(Place, 0.0) * BesideCm);
			// Nothing between the two, so it isn't behind a wall. Then the ground, so it isn't over an edge.
			FHitResult Ground;
			if (GetWorld()->SweepTestByObjectType(From, Level, FQuat::Identity, Solid, FCollisionShape::MakeSphere(Capsule->GetUnscaledCapsuleRadius() * 0.8f), Params)
				|| !GetWorld()->LineTraceSingleByObjectType(Ground, Level, Level - FVector(0.0, 0.0, HalfHeight + BesideStepCm), Solid, Params))
			{
				continue;
			}
			const FVector Spot = Ground.Location + FVector(0.0, 0.0, HalfHeight + 5.0);
			if (FMath::Abs(Spot.Z - From.Z) <= BesideStepCm && IsSpotFree(Spot))
			{
				OutTransform = FTransform(Facing, Spot);
				return true;
			}
		}
	}
	return false;
}

APlayerStart* ASweepSnipeGameMode::PickStart(const AController& Player, TConstArrayView<APlayerStart*> Starts)
{
	const SweepSnipe::FSpawnParams Params = SweepSnipe::FSpawnParams::FromSettings(USweepSnipeMatchSettings::Get());
	const SweepSnipe::FSpawnPlayer SpawnPlayer = SpawnPlayerOf(Player);
	const double Now = GetWorld()->GetTimeSeconds();
	TArray<APlayerStart*> Free;
	TArray<float> Weights;
	for (APlayerStart* Start : Starts)
	{
		if (IsStartFree(*Start))
		{
			Free.Add(Start);
			Weights.Add(SpawnHistory.Weigh(SpawnPlayer, Start->GetActorLocation(), Now, Params));
			UE_LOG(LogSweepSnipeGame, VeryVerbose, TEXT("  %s: %.0f"), *Start->GetName(), Weights.Last());
		}
	}
	const int32 Best = SweepSnipe::PickHeaviest(Weights, SpawnRandom);
	if (Best == INDEX_NONE)
	{
		return nullptr;
	}
	UE_LOG(LogSweepSnipeGame, Verbose, TEXT("%s gets %s at %s, weight %.0f, of %d free"), Player.PlayerState ? *Player.PlayerState->GetPlayerName() : TEXT("Someone"), *Free[Best]->GetName(),
		*Free[Best]->GetActorLocation().ToCompactString(), Weights[Best], Free.Num());
	return Free[Best];
}

AActor* ASweepSnipeGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	if (!Player)
	{
		return Super::ChoosePlayerStart_Implementation(Player);
	}
	TArray<APlayerStart*> Starting;
	TArray<APlayerStart*> Own;
	TArray<APlayerStart*> Respawns;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		if (It->PlayerStartTag == RespawnTag)
		{
			Respawns.Add(*It);
			continue;
		}
		Starting.Add(*It);
		if (IsStartFor(**It, *Player))
		{
			Own.Add(*It);
		}
	}
	RecordPresence(); // Up to date, for whoever has just spawned or moved.

	APlayerStart* Start = Entered.Contains(Player) ? nullptr : PickStart(*Player, Own);
	if (!Start)
	{
		Start = PickStart(*Player, Respawns);
	}
	// A level without respawn points, or with something on every one of them.
	return Start ? Start : PickStart(*Player, Starting);
}

// ---------------------------------------------------------------------------------------------------------------------
// Bots

int32 ASweepSnipeGameMode::GetMaxPlayers(int32 Humans) const
{
	return Humans + USweepSnipeMatchSettings::Get().MaxBots;
}

void ASweepSnipeGameMode::SetBots(const FString& Bots, EBotDifficulty Difficulty)
{
	WantedBots = GetNumTeams() > 0 ? SweepSnipe::Bots::ParseTeamBots(Bots, GetMaxPlayers(0)) : TArray<int32>({ FMath::Max(FCString::Atoi(*Bots), 0) });
	BotDifficulty = Difficulty;
	OnBotsChanged();
}

void ASweepSnipeGameMode::SetTeamBots(int32 Team, int32 Count)
{
	if (WantedBots.IsValidIndex(Team))
	{
		WantedBots[Team] = FMath::Clamp(Count, 0, GetMaxPlayers(0));
		OnBotsChanged();
	}
}

void ASweepSnipeGameMode::SetBotDifficulty(EBotDifficulty Difficulty)
{
	BotDifficulty = Difficulty;
	OnBotsChanged();
}

void ASweepSnipeGameMode::UpdateBots(bool bMayAdd)
{
	int32 Lacking = INDEX_NONE;
	for (int32 Team = 0; Team < WantedBots.Num(); ++Team)
	{
		TArray<ASweepSnipeBotController*> Bots;
		int32 Humans = 0;
		for (AController* Player : GetPlayers())
		{
			const ASweepSnipePlayerState* State = Player->GetPlayerState<ASweepSnipePlayerState>();
			if (GetNumTeams() > 0 && (!State || State->GetTeam() != Team))
			{
				continue;
			}
			if (ASweepSnipeBotController* Bot = Cast<ASweepSnipeBotController>(Player))
			{
				Bots.Add(Bot);
			}
			else
			{
				++Humans;
			}
		}

		const int32 Keep = SweepSnipe::Bots::BotsToKeep(WantedBots[Team], Humans, GetMaxPlayers(Humans));
		for (int32 Index = Bots.Num() - 1; Index >= 0; --Index)
		{
			if (Bots.Num() > Keep || Bots[Index]->GetDifficulty() != BotDifficulty)
			{
				RemoveBot(*Bots[Index]);
				Bots.RemoveAt(Index);
			}
		}
		if (Bots.Num() < Keep && Lacking == INDEX_NONE)
		{
			Lacking = Team;
		}
	}
	if (!bMayAdd || Lacking == INDEX_NONE)
	{
		return;
	}
	if (UBotNavigationSubsystem* Navigation = GetWorld()->GetSubsystem<UBotNavigationSubsystem>())
	{
		Navigation->Build();
		if (Navigation->IsReady())
		{
			AddBot(Lacking);
		}
	}
}

void ASweepSnipeGameMode::AddBot(int32 Team)
{
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	ASweepSnipeBotController* Bot = GetWorld()->SpawnActor<ASweepSnipeBotController>(Params);
	if (!Bot || !Bot->PlayerState)
	{
		return;
	}
	Bot->SetDifficulty(BotDifficulty);
	const TArray<FString>& Names = USweepSnipeMatchSettings::Get().BotNames;
	ChangeName(Bot, Names.IsEmpty() ? FString(TEXT("Bot")) : Names[NextBotName++ % Names.Num()], false);
	UE_LOG(LogSweepSnipeGame, Log, TEXT("Bot %s joins (%s)"), *Bot->PlayerState->GetPlayerName(), *StaticEnum<EBotDifficulty>()->GetNameStringByValue(int64(BotDifficulty)));

	if (GetNumTeams() > 0)
	{
		Bot->GetPlayerState<ASweepSnipePlayerState>()->SetTeam(Team);
	}
	OnPlayerJoining(*Bot);
	RestartPlayer(Bot);
	OnPlayerJoined(*Bot);
	Announce(JoinedMessage(*Bot));
}

void ASweepSnipeGameMode::RemoveBot(ASweepSnipeBotController& Bot)
{
	UE_LOG(LogSweepSnipeGame, Log, TEXT("Bot %s leaves"), *Bot.PlayerState->GetPlayerName());
	APawn* Pawn = Bot.GetPawn();
	Bot.Destroy(); // Logs out, as a human's controller does.
	if (Pawn)
	{
		Pawn->Destroy();
	}
}

void ASweepSnipeGameMode::RestartPlayer(AController* NewPlayer)
{
	if (!NewPlayer || NewPlayer->IsActorBeingDestroyed() || !MaySpawn())
	{
		return;
	}
	int32 Starts = 0;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		++Starts;
	}
	if (Starts == 0)
	{
		Super::RestartPlayer(NewPlayer);
		return;
	}
	FTransform Spawn;
	if (!NewPlayer->GetPawn() && !Entered.Contains(NewPlayer) && FindSpotBesideStart(*NewPlayer, Spawn))
	{
		RestartPlayerAtTransform(NewPlayer, Spawn);
	}
	else if (!NewPlayer->GetPawn() && NewPlayer->IsA<ASweepSnipeBotController>() && Starts < GetPlayers().Num() && FindBotSpawn(Spawn))
	{
		RestartPlayerAtTransform(NewPlayer, Spawn);
	}
	else if (AActor* Start = ChoosePlayerStart(NewPlayer))
	{
		RestartPlayerAtPlayerStart(NewPlayer, Start);
	}
	if (NewPlayer->GetPawn())
	{
		Entered.Add(NewPlayer);
		return;
	}

	// Nowhere is free, so they wait.
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, Waiting = TWeakObjectPtr<AController>(NewPlayer)]()
	{
		if (Waiting.IsValid() && !Waiting->GetPawn())
		{
			RestartPlayer(Waiting.Get());
		}
	}), NoRoomRetrySeconds, false);
}

bool ASweepSnipeGameMode::FindBotSpawn(FTransform& OutTransform) const
{
	const USweepSnipeMatchSettings& Settings = USweepSnipeMatchSettings::Get();
	const UBotNavigationSubsystem* Navigation = GetWorld()->GetSubsystem<UBotNavigationSubsystem>();
	TArray<FVector> Starts;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		Starts.Add(It->GetActorLocation());
	}
	if (!Navigation || Starts.IsEmpty())
	{
		return false;
	}
	const float HalfHeight = GetDefault<ASweepSnipeCharacter>()->GetDefaultHalfHeight();
	for (int32 Try = 0; Try < 40; ++Try)
	{
		const FVector& Start = Starts[FMath::RandHelper(Starts.Num())];
		FVector Point;
		if (!Navigation->RandomPoint(Start, Settings.BotSpawnMaxMetres * 100.f, Point))
		{
			continue;
		}
		bool bClear = true;
		for (TActorIterator<ASweepSnipeCharacter> It(GetWorld()); It && bClear; ++It)
		{
			bClear = FVector::DistSquared(It->GetActorLocation(), Point) >= FMath::Square(Settings.BotSpawnMinMetres * 100.f);
		}
		if (bClear)
		{
			OutTransform = FTransform(FRotator(0.0, (Start - Point).Rotation().Yaw, 0.0), Point + FVector(0.0, 0.0, HalfHeight + 5.f));
			return true;
		}
	}
	return false;
}

#undef LOCTEXT_NAMESPACE

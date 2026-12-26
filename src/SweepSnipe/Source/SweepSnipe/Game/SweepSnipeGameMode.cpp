// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeGameMode.h"
#include "Bot/BotMath.h"
#include "Bot/BotNavigationSubsystem.h"
#include "Bot/SweepSnipeBotController.h"
#include "Combat/VitalsComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Player/SweepSnipeCharacter.h"
#include "Player/SweepSnipePlayerController.h"
#include "Settings/SweepSnipeSettings.h"
#include "TimerManager.h"
#include "UI/SweepSnipeHUD.h"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeGame, Log, All);

namespace
{
	FAutoConsoleCommandWithWorldAndArgs BotsCommand(
		TEXT("ss.Bots"),
		TEXT("ss.Bots <count> [Easy|Normal|Hard]: how many bots to keep in the match. Only where the match runs."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ASweepSnipeGameMode* GameMode = World ? World->GetAuthGameMode<ASweepSnipeGameMode>() : nullptr;
			if (!GameMode || Args.IsEmpty() || !Args[0].IsNumeric())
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
			GameMode->SetBots(FCString::Atoi(*Args[0]), Difficulty);
		}));
}

ASweepSnipeGameMode::ASweepSnipeGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = ASweepSnipeCharacter::StaticClass();
	PlayerControllerClass = ASweepSnipePlayerController::StaticClass();
	HUDClass = ASweepSnipeHUD::StaticClass();
	GameStateClass = ASweepSnipeGameState::StaticClass();
	PlayerStateClass = ASweepSnipePlayerState::StaticClass();
}

void ASweepSnipeGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	WantedBots = UGameplayStatics::GetIntOption(Options, TEXT("Bots"), 0);
	const FString Difficulty = UGameplayStatics::ParseOption(Options, TEXT("BotDifficulty"));
	if (!Difficulty.IsEmpty() && !SweepSnipe::Bots::ParseDifficulty(Difficulty, BotDifficulty))
	{
		UE_LOG(LogSweepSnipeGame, Warning, TEXT("Unknown BotDifficulty '%s'"), *Difficulty);
	}
}

void ASweepSnipeGameMode::PostLogin(APlayerController* NewPlayer)
{
	UpdateBots(false); // The newcomer counts already, so this frees a place for them.
	if (NewPlayer)
	{
		OnPlayerJoining(*NewPlayer);
	}
	Super::PostLogin(NewPlayer);
	if (NewPlayer)
	{
		OnPlayerJoined(*NewPlayer);
	}
}

void ASweepSnipeGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateBots(true);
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

void ASweepSnipeGameMode::OnPlayerKilled(ASweepSnipeCharacter* Victim, AController* Killer)
{
	if (Victim)
	{
		CountKill(*Victim, Killer);
		RespawnAfterDelay(*Victim);
	}
}

void ASweepSnipeGameMode::CountKill(const ASweepSnipeCharacter& Victim, const AController* Killer)
{
	ASweepSnipePlayerState::CountKill(Victim.GetController(), Killer, Victim.GetVitals()->GetAttackers());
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
		if (ASweepSnipeCharacter* Dead = WeakVictim.Get())
		{
			Dead->Destroy();
		}
		if (AController* Controller = WeakController.Get())
		{
			RestartPlayer(Controller);
		}
	}), USweepSnipeSettings::Get().RespawnSeconds, false);
}

// ---------------------------------------------------------------------------------------------------------------------
// Bots

int32 ASweepSnipeGameMode::GetMaxPlayers(int32 Humans) const
{
	return Humans + USweepSnipeSettings::Get().MaxBots;
}

void ASweepSnipeGameMode::SetBots(int32 Count, EBotDifficulty Difficulty)
{
	WantedBots = FMath::Max(Count, 0);
	BotDifficulty = Difficulty;
}

void ASweepSnipeGameMode::UpdateBots(bool bMayAdd)
{
	TArray<ASweepSnipeBotController*> Bots;
	int32 Humans = 0;
	for (AController* Player : GetPlayers())
	{
		if (ASweepSnipeBotController* Bot = Cast<ASweepSnipeBotController>(Player))
		{
			Bots.Add(Bot);
		}
		else
		{
			++Humans;
		}
	}

	const int32 Keep = SweepSnipe::Bots::BotsToKeep(WantedBots, Humans, GetMaxPlayers(Humans));
	for (int32 Index = Bots.Num() - 1; Index >= 0; --Index)
	{
		if (Bots.Num() > Keep || Bots[Index]->GetDifficulty() != BotDifficulty)
		{
			RemoveBot(*Bots[Index]);
			Bots.RemoveAt(Index);
		}
	}
	if (!bMayAdd || Bots.Num() >= Keep)
	{
		return;
	}
	if (UBotNavigationSubsystem* Navigation = GetWorld()->GetSubsystem<UBotNavigationSubsystem>())
	{
		Navigation->Build();
		if (Navigation->IsReady())
		{
			AddBot();
		}
	}
}

void ASweepSnipeGameMode::AddBot()
{
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	ASweepSnipeBotController* Bot = GetWorld()->SpawnActor<ASweepSnipeBotController>(Params);
	if (!Bot || !Bot->PlayerState)
	{
		return;
	}
	Bot->SetDifficulty(BotDifficulty);
	const TArray<FString>& Names = USweepSnipeSettings::Get().BotNames;
	ChangeName(Bot, Names.IsEmpty() ? FString(TEXT("Bot")) : Names[NextBotName++ % Names.Num()], false);
	UE_LOG(LogSweepSnipeGame, Log, TEXT("Bot %s joins (%s)"), *Bot->PlayerState->GetPlayerName(), *StaticEnum<EBotDifficulty>()->GetNameStringByValue(int64(BotDifficulty)));

	OnPlayerJoining(*Bot);
	RestartPlayer(Bot);
	OnPlayerJoined(*Bot);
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
	if (NewPlayer && !NewPlayer->GetPawn() && NewPlayer->IsA<ASweepSnipeBotController>())
	{
		int32 Starts = 0;
		for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
		{
			++Starts;
		}
		FTransform Spawn;
		if (Starts < GetPlayers().Num() && FindBotSpawn(Spawn))
		{
			RestartPlayerAtTransform(NewPlayer, Spawn);
			return;
		}
	}
	Super::RestartPlayer(NewPlayer);
}

bool ASweepSnipeGameMode::FindBotSpawn(FTransform& OutTransform) const
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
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

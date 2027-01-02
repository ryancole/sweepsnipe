// Copyright Epic Games, Inc. All Rights Reserved.

#include "PackageTestController.h"
#include "Engine/World.h"
#include "Game/SweepSnipeGameState.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Player/SweepSnipeMenuPlayerController.h"
#include "Player/SweepSnipePlayerController.h"
#include "Settings/SweepSnipeSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogPackageTest, Log, All);

namespace
{
	constexpr float MenuSeconds = 5.f;
	/** For joining, loading and the like. Playing may take as long as test-package.ps1 allows. */
	constexpr float StepSeconds = 90.f;
}

void UPackageTestController::Say(const FString& What)
{
	UE_LOG(LogPackageTest, Display, TEXT("PACKAGE TEST: %s"), *What);
	MarkHeartbeatActive(What);
}

void UPackageTestController::Fail(const FString& Why)
{
	UE_LOG(LogPackageTest, Display, TEXT("PACKAGE TEST FAILED: %s"), *Why);
	EndTest(1);
}

bool UPackageTestController::IsAtMenu() const
{
	return Cast<ASweepSnipeMenuPlayerController>(GetFirstPlayerController()) != nullptr;
}

void USweepSnipeBootTestController::OnTick(float TimeDelta)
{
	if (!IsAtMenu())
	{
		return;
	}
	if (SecondsAtMenu == 0.f)
	{
		Say(TEXT("at the main menu"));
	}
	SecondsAtMenu += TimeDelta;
	if (SecondsAtMenu < MenuSeconds)
	{
		return;
	}
	for (const FPlayableMap& Map : USweepSnipeSettings::Get().Maps)
	{
		const FString Package = Map.Map.GetLongPackageName();
		if (!FPackageName::DoesPackageExist(Package))
		{
			Fail(FString::Printf(TEXT("the map %s isn't in the game"), *Package));
			return;
		}
	}
	Say(FString::Printf(TEXT("all %d maps are there"), USweepSnipeSettings::Get().Maps.Num()));
	EndTest(0);
}

void USweepSnipeMatchTestController::GoTo(EStep Next, const FString& What)
{
	Step = Next;
	SecondsInStep = 0.f;
	Say(What);
}

void USweepSnipeMatchTestController::OnTick(float TimeDelta)
{
	SecondsInStep += TimeDelta;
	if (Step != EStep::Playing && SecondsInStep > StepSeconds)
	{
		Fail(FString::Printf(TEXT("nothing happened for %.0f s, in step %d"), StepSeconds, int32(Step)));
		return;
	}
	if (Step > EStep::Joining && Step != EStep::Leaving && IsAtMenu())
	{
		Fail(TEXT("the connection to the server was lost"));
		return;
	}

	APlayerController* Player = GetFirstPlayerController();
	const ASweepSnipeGameState* Match = GetWorld() ? GetWorld()->GetGameState<ASweepSnipeGameState>() : nullptr;
	switch (Step)
	{
	case EStep::Menu:
		if (IsAtMenu() && SecondsInStep > 2.f)
		{
			FString Server;
			FParse::Value(FCommandLine::Get(), TEXT("TestServer="), Server);
			GoTo(EStep::Joining, TEXT("joining ") + Server);
			Player->ClientTravel(Server, TRAVEL_Absolute);
		}
		break;
	case EStep::Joining:
		// Back at the menu with nothing to say about it, the time runs out.
		if (ASweepSnipePlayerController* Joined = Cast<ASweepSnipePlayerController>(Player); Joined && Match && Match->IsInLobby())
		{
			Joined->Server_SetReady(true);
			GoTo(EStep::Lobby, TEXT("in the lobby, and ready"));
		}
		break;
	case EStep::Lobby:
		if (Match && !Match->IsInLobby())
		{
			GoTo(EStep::Playing, FString::Printf(TEXT("playing to %d"), Match->GetKillsToWin()));
		}
		break;
	case EStep::Playing:
		if (!Match)
		{
			break;
		}
		if (Match->GetDuelPhase() == SweepSnipe::EDuelPhase::MatchOver)
		{
			const int32 Winner = Match->GetWinnerTeam();
			if (!bHadPawn || Winner == INDEX_NONE || Match->GetTeamScore(Winner) < Match->GetKillsToWin())
			{
				Fail(FString::Printf(TEXT("the match ended without being won: winner %d, %s"), Winner, bHadPawn ? TEXT("played") : TEXT("never in the level")));
				return;
			}
			GoTo(EStep::Result, FString::Printf(TEXT("won by team %d, %d to %d"), Winner, Match->GetTeamScore(Winner), Match->GetTeamScore(1 - Winner)));
		}
		else if (Player && Player->GetPawn())
		{
			bHadPawn = true;
			Play(*Player);
		}
		break;
	case EStep::Result:
		if (ASweepSnipePlayerController* Done = Cast<ASweepSnipePlayerController>(Player); Done && Match && Match->IsInLobby())
		{
			GoTo(EStep::Leaving, TEXT("back in the lobby, leaving"));
			Done->Leave();
		}
		break;
	case EStep::Leaving:
		if (IsAtMenu() && SecondsInStep > 2.f)
		{
			Say(TEXT("back at the main menu"));
			EndTest(0);
		}
		break;
	}
}

void USweepSnipeMatchTestController::Play(APlayerController& Player)
{
	// By key, as a player would: forward all the time, and a shot every other tick.
	auto Press = [&Player](const FKey& Key, bool bDown)
	{
		Player.InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, Key, bDown ? IE_Pressed : IE_Released, FPlatformTime::Cycles64()));
	};
	Press(EKeys::W, true);
	Press(EKeys::LeftMouseButton, ++PlayTicks % 2 == 1);
}

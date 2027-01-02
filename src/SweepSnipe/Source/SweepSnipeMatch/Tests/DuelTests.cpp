// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/VitalsComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Effects/Corpse.h"
#include "Engine/Player.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Game/DuelRules.h"
#include "Game/SweepSnipeDuelGameMode.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/PlayerStart.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Net/OnlineEngineInterface.h"
#include "Player/SweepSnipeCharacter.h"
#include "Player/SweepSnipePlayerController.h"
#include "Settings/SweepSnipeMatchSettings.h"
#include "Settings/SweepSnipeSettings.h"
#include "Tests/TestWorld.h"
#include "UI/HudState.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SweepSnipe;

namespace SweepSnipeDuelTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	FDuelParams Params()
	{
		FDuelParams P;
		P.KillsToWin = 2;
		P.CountdownSeconds = 3.f;
		P.MatchOverSeconds = 5.f;
		return P;
	}

	/** Takes both players from the lobby into a match. */
	void StartMatch(SweepSnipeTests::FTestWorld& Test, TConstArrayView<ASweepSnipePlayerController*> Players)
	{
		for (ASweepSnipePlayerController* Player : Players)
		{
			Player->Server_SetReady(true);
		}
		Test.Run(0.1f);
	}
}

using namespace SweepSnipeDuelTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeDuelFlowTest, "SweepSnipe.Game.DuelFlow", TestFlags)
bool FSweepSnipeDuelFlowTest::RunTest(const FString& Parameters)
{
	FDuelRules Rules(Params());
	Rules.SetTeamSizes(1, 0);
	TestFalse(TEXT("One player can't start"), Rules.Start());
	Rules.SetTeamSizes(1, 1);
	Rules.Tick(100.f);
	TestTrue(TEXT("Two wait in the lobby until they start"), Rules.GetPhase() == EDuelPhase::Lobby);
	TestFalse(TEXT("No firing in the lobby"), Rules.IsCombatAllowed());
	TestFalse(TEXT("Lobby kills don't count"), Rules.OnKill(0, 1));

	TestTrue(TEXT("Two can start"), Rules.Start());
	TestTrue(TEXT("Countdown"), Rules.GetPhase() == EDuelPhase::Countdown);
	TestFalse(TEXT("No firing in the countdown"), Rules.IsCombatAllowed());
	TestFalse(TEXT("Countdown kills don't count"), Rules.OnKill(0, 1));
	Rules.Tick(2.f);
	TestTrue(TEXT("Still counting down"), Rules.GetPhase() == EDuelPhase::Countdown);
	Rules.Tick(1.5f);
	TestTrue(TEXT("Playing"), Rules.GetPhase() == EDuelPhase::Playing);
	TestTrue(TEXT("Firing allowed"), Rules.IsCombatAllowed());
	TestFalse(TEXT("Can't start again"), Rules.Start());

	TestTrue(TEXT("Kill counts"), Rules.OnKill(1, 0));
	TestEqual(TEXT("Slot 1 scored"), Rules.GetScore(1), 1);
	Rules.Tick(100.f);
	TestTrue(TEXT("Play goes on"), Rules.GetPhase() == EDuelPhase::Playing);

	// A death nobody scores: the victim's own doing.
	TestTrue(TEXT("Unscored death counts"), Rules.OnKill(INDEX_NONE, 1));
	TestEqual(TEXT("No point for slot 0"), Rules.GetScore(0), 0);
	TestEqual(TEXT("No point for slot 1"), Rules.GetScore(1), 1);
	TestTrue(TEXT("Still playing"), Rules.GetPhase() == EDuelPhase::Playing);

	TestTrue(TEXT("Winning kill"), Rules.OnKill(1, 0));
	TestTrue(TEXT("Match over"), Rules.GetPhase() == EDuelPhase::MatchOver);
	TestFalse(TEXT("Nothing counts after it"), Rules.OnKill(0, 1));
	TestEqual(TEXT("Winner"), Rules.GetWinner(), 1);
	Rules.Tick(4.f);
	TestTrue(TEXT("Result still showing"), Rules.GetPhase() == EDuelPhase::MatchOver);
	Rules.Tick(1.5f);
	TestTrue(TEXT("Back to the lobby"), Rules.GetPhase() == EDuelPhase::Lobby);
	TestEqual(TEXT("Scores reset"), Rules.GetScore(0) + Rules.GetScore(1), 0);
	TestEqual(TEXT("No winner"), Rules.GetWinner(), int32(INDEX_NONE));
	TestTrue(TEXT("And another match"), Rules.Start() && Rules.GetPhase() == EDuelPhase::Countdown);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeDuelTradeTest, "SweepSnipe.Game.DuelTrade", TestFlags)
bool FSweepSnipeDuelTradeTest::RunTest(const FString& Parameters)
{
	// Both score. A match can't be won on a tie.
	FDuelParams Params;
	Params.KillsToWin = 2;
	FDuelRules Rules(Params);
	Rules.SetTeamSizes(1, 1);
	Rules.Start();
	auto Trade = [&Rules]() { return Rules.OnKill(0, 1) && Rules.OnKill(1, 0, true); };
	Rules.Tick(10.f);
	TestTrue(TEXT("Both count"), Trade() && Rules.GetScore(0) == 1 && Rules.GetScore(1) == 1);
	TestTrue(TEXT("Both reach the target"), Trade() && Rules.GetScore(0) == 2 && Rules.GetScore(1) == 2);
	TestTrue(TEXT("Nobody wins yet"), Rules.GetPhase() == EDuelPhase::Playing && Rules.GetWinner() == INDEX_NONE);
	TestTrue(TEXT("The next kill decides it"), Rules.OnKill(1, 0) && Rules.GetPhase() == EDuelPhase::MatchOver && Rules.GetWinner() == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeTeamRulesTest, "SweepSnipe.Game.Teams.Rules", TestFlags)
bool FSweepSnipeTeamRulesTest::RunTest(const FString& Parameters)
{
	FDuelRules Rules(Params());
	Rules.SetTeamSizes(4, 0);
	TestFalse(TEXT("Everyone on one side can't start"), Rules.Start());
	Rules.SetTeamSizes(2, 4);
	Rules.SetKillsToWin(3);
	TestTrue(TEXT("Teams needn't be as large"), Rules.Start());
	Rules.SetKillsToWin(1);
	TestEqual(TEXT("The score to reach is settled once it starts"), Rules.GetParams().KillsToWin, 3);
	Rules.Tick(3.5f);
	Rules.OnKill(0, 1);
	TestTrue(TEXT("A teammate's death counts"), Rules.OnKill(0, 0));
	TestEqual(TEXT("And costs a point"), Rules.GetScore(0), 0);
	Rules.OnKill(0, 0);
	TestEqual(TEXT("Below nothing too"), Rules.GetScore(0), -1);
	Rules.SetTeamSizes(1, 4);
	TestTrue(TEXT("Goes on while both have someone"), Rules.GetPhase() == EDuelPhase::Playing && Rules.GetScore(0) == -1);
	Rules.SetTeamSizes(0, 4);
	TestTrue(TEXT("Not after"), Rules.GetPhase() == EDuelPhase::Lobby);
	return true;
}

namespace SweepSnipeDuelTests
{
	/** A lobby anyone can join, on flat ground with a starting point for each team. */
	struct FTeams
	{
		SweepSnipeTests::FTestWorld Test{ ASweepSnipeDuelGameMode::StaticClass() };
		ASweepSnipeDuelGameMode* GameMode = Test.World->GetAuthGameMode<ASweepSnipeDuelGameMode>();
		const ASweepSnipeGameState* State = Test.World->GetGameState<ASweepSnipeGameState>();
		APlayerStart* Starts[2];
		TArray<ASweepSnipePlayerController*> Players;

		explicit FTeams(int32 Count)
		{
			AStaticMeshActor* Ground = Test.World->SpawnActor<AStaticMeshActor>(FVector(0.0, 0.0, -50.0), FRotator::ZeroRotator);
			Ground->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
			Ground->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Ground->SetActorScale3D(FVector(100.0, 100.0, 1.0));
			for (int32 Team = 0; Team < 2; ++Team)
			{
				Starts[Team] = Test.World->SpawnActor<APlayerStart>(FVector(Team * 4000.0 - 2000.0, 0.0, 100.0), FRotator::ZeroRotator);
				Starts[Team]->PlayerStartTag = FName(*FString::Printf(TEXT("Slot%d"), Team));
			}
			for (int32 Index = 0; Index < 8; ++Index)
			{
				Test.World->SpawnActor<APlayerStart>(FVector(Index * 500.0 - 1750.0, 3000.0, 100.0), FRotator::ZeroRotator)->PlayerStartTag = TEXT("Respawn");
			}
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Join();
			}
		}

		ASweepSnipePlayerController* Join(const FString& Account = FString())
		{
			ASweepSnipePlayerController* Player = Test.World->SpawnActor<ASweepSnipePlayerController>();
			Player->Player = NewObject<UPlayer>(Player);
			Player->GetPlayerState<ASweepSnipePlayerState>()->SetAccountId(Account.IsEmpty() ? FString::Printf(TEXT("Account%d"), Players.Num()) : Account);
			GameMode->PostLogin(Player);
			Players.Add(Player);
			return Player;
		}
		ASweepSnipePlayerState* StateOf(int32 Index) const { return Players[Index]->GetPlayerState<ASweepSnipePlayerState>(); }
		FString TeamText() const
		{
			return FString::JoinBy(Players, TEXT(""), [](const ASweepSnipePlayerController* Player) { return FString::FromInt(Player->GetPlayerState<ASweepSnipePlayerState>()->GetTeam()); });
		}
		bool Play()
		{
			StartMatch(Test, Players);
			for (float Time = 0.f; Time < 10.f && State->GetDuelPhase() == EDuelPhase::Countdown; Time += 0.1f)
			{
				Test.Run(0.1f);
			}
			return State->GetDuelPhase() == EDuelPhase::Playing;
		}
		void Kill(int32 Victim, int32 Killer)
		{
			CastChecked<ASweepSnipeCharacter>(Players[Victim]->GetPawn())->GetVitals()->ApplyBlast(0.f, true, Players[Killer], FVector::ZeroVector, FVector::ForwardVector, EWeaponKind::Grenade);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeTeamLobbyTest, "SweepSnipe.Game.Teams.Lobby", TestFlags)
bool FSweepSnipeTeamLobbyTest::RunTest(const FString& Parameters)
{
	FTeams Teams(3);
	const int32 PerPlayer = USweepSnipeMatchSettings::Get().DuelKillsToWin;
	TestEqual(TEXT("Newcomers go to the smaller team"), Teams.TeamText(), FString(TEXT("010")));
	TestEqual(TEXT("The score goes by the larger one"), Teams.State->GetKillsToWin(), 2 * PerPlayer);
	Teams.Players[2]->Server_SetTeam(1);
	Teams.Players[0]->Server_SetTeam(2);
	TestEqual(TEXT("Players pick their team, of those there are"), Teams.TeamText(), FString(TEXT("011")));
	Teams.Players[0]->Server_SetTeam(1);
	StartMatch(Teams.Test, Teams.Players);
	TestTrue(TEXT("Everyone on one team can't play"), Teams.State->IsInLobby() && Teams.State->GetPhaseTimeLeft() == 0.f);
	Teams.Players[0]->Server_SetTeam(0);
	TestFalse(TEXT("Whoever changes sides has to get ready again"), Teams.StateOf(0)->IsReady());

	Teams.Players[1]->Server_SetBots(0, 2);
	Teams.Players[1]->Server_SetKillsToWin(7);
	TestTrue(TEXT("Only the host sets anything"), Teams.State->GetWantedBots(0) == 0 && Teams.State->GetHostKillsToWin() == 0);
	Teams.Players[0]->Server_SetBots(0, 9);
	Teams.Players[0]->Server_SetKillsToWin(7);
	TestTrue(TEXT("The host does"), Teams.State->GetWantedBots(0) == MaxTeamSize && Teams.State->GetKillsToWin() == 7);
	TestFalse(TEXT("Everyone has to get ready for that"), Teams.StateOf(1)->IsReady());
	Teams.Players[0]->Server_SetKillsToWin(0);
	TestEqual(TEXT("Back to the size of the teams, bots included"), Teams.State->GetKillsToWin(), 4 * PerPlayer);
	Teams.Players[0]->Server_SetBots(0, 0);

	for (int32 Index = 3; Index < 8; ++Index)
	{
		FString Error;
		Teams.GameMode->PreLogin(FString(), TEXT("1.2.3.4"), FUniqueNetIdRepl(), Error);
		TestTrue(TEXT("There's room"), !Error.Contains(TEXT("full")));
		Teams.Join();
	}
	TestEqual(TEXT("Four on each side"), Teams.TeamText(), FString(TEXT("01100101")));
	FString Error;
	Teams.GameMode->PreLogin(FString(), TEXT("1.2.3.4"), FUniqueNetIdRepl(), Error);
	TestTrue(TEXT("No more"), !Error.IsEmpty());
	Teams.Players[0]->Server_SetTeam(1);
	TestEqual(TEXT("Nor on a full team"), Teams.StateOf(0)->GetTeam(), 0);

	StartMatch(Teams.Test, Teams.Players);
	TestTrue(TEXT("Four against four"), Teams.State->GetDuelPhase() == EDuelPhase::Countdown);
	for (int32 Index = 0; Index < 8; ++Index)
	{
		const APawn* Pawn = Teams.Players[Index]->GetPawn();
		TestTrue(TEXT("Side by side at their own end"), Pawn && FVector::Dist2D(Pawn->GetActorLocation(), Teams.Starts[Teams.StateOf(Index)->GetTeam()]->GetActorLocation()) < 500.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeTeamMatchTest, "SweepSnipe.Game.Teams.Match", TestFlags)
bool FSweepSnipeTeamMatchTest::RunTest(const FString& Parameters)
{
	FTeams Teams(3); // 0 and 2 against 1.
	TArray<FMatchRecord> Records;
	Teams.GameMode->OnMatchRecorded.AddLambda([&Records](const FMatchRecord& Record) { Records.Add(Record); });
	Teams.Players[0]->Server_SetKillsToWin(2);
	if (!TestTrue(TEXT("Starts"), Teams.Play()))
	{
		return false;
	}
	const float RespawnSeconds = USweepSnipeSettings::Get().RespawnSeconds + 0.5f;
	Teams.Kill(1, 2);
	auto Plates = [](const USkeletalMeshComponent* Mesh)
	{
		const UMaterialInterface* Material = Mesh ? Mesh->GetMaterial(Mesh->GetMaterialIndex(TEXT("Plate"))) : nullptr;
		FLinearColor Color = FLinearColor::Transparent;
		return Material && Material->GetVectorParameterValue(FName(TEXT("Color")), Color) ? Color : FLinearColor::Transparent;
	};
	const TArray<FTeamColors>& Colors = USweepSnipeSettings::Get().TeamColors;
	for (const int32 Index : { 0, 2 })
	{
		TInlineComponentArray<USkeletalMeshComponent*> Meshes(Teams.Players[Index]->GetPawn());
		TestEqual(TEXT("The body, the owner's own and their arms"), Meshes.Num(), 3);
		for (const USkeletalMeshComponent* Mesh : Meshes)
		{
			TestEqual(TEXT("Red wears red"), Plates(Mesh), Colors[0].Plates);
		}
	}
	TActorIterator<ACorpse> Corpse(Teams.Test.World);
	TestTrue(TEXT("A corpse keeps its team's colors"), Corpse && Plates(Corpse->FindComponentByClass<USkeletalMeshComponent>()) == Colors[1].Plates);
	TestTrue(TEXT("A kill is the team's"), Teams.State->GetTeamScore(0) == 1 && Teams.StateOf(2)->GetKills() == 1 && Teams.StateOf(0)->GetKills() == 0);
	Teams.Kill(0, 2);
	TestTrue(TEXT("A teammate costs a point, and isn't a kill"), Teams.State->GetTeamScore(0) == 0 && Teams.StateOf(2)->GetKills() == 1 && Teams.StateOf(0)->GetDeaths() == 1);
	Teams.Test.Run(RespawnSeconds);

	ASweepSnipePlayerController* Late = Teams.Join();
	TestTrue(TEXT("Someone who joins plays at once, on the smaller team"), Teams.StateOf(3)->GetTeam() == 1 && Late->GetPawn() && Teams.State->GetDuelPhase() == EDuelPhase::Playing);
	Teams.Kill(0, 3);
	Late->Destroy();
	TestTrue(TEXT("The match goes on without them"), Teams.State->GetDuelPhase() == EDuelPhase::Playing && Teams.State->GetTeamScore(1) == 1);
	Teams.Players.RemoveAt(3);
	Teams.Join(TEXT("Account3"));
	TestEqual(TEXT("Whoever comes back is who they were"), Teams.StateOf(3)->GetDuelSlot(), 3);
	Teams.Players[2]->Destroy();
	Teams.Test.Run(RespawnSeconds);
	Teams.Kill(0, 1);
	TestTrue(TEXT("Won"), Teams.State->GetDuelPhase() == EDuelPhase::MatchOver && Teams.State->GetWinnerTeam() == 1);
	TestTrue(TEXT("By a team"), Teams.State->GetLastResult().Winner.IsEmpty() && Teams.State->GetLastResult().WinnerTeam == 1);
	Teams.Test.Run(USweepSnipeMatchSettings::Get().DuelMatchOverSeconds + 0.5f);
	if (!TestTrue(TEXT("Recorded"), Teams.State->IsInLobby() && Records.Num() == 1 && Records[0].Players.Num() == 4))
	{
		return false;
	}
	FMatchRecord& Record = Records[0];
	TestTrue(TEXT("Who won"), Record.HasWon(*Record.Find(1)) && Record.HasWon(*Record.Find(3)) && !Record.HasWon(*Record.Find(0)));
	TestTrue(TEXT("Who left"), Record.Find(2)->bLeft && Record.Find(2)->Kills == 1 && Record.Find(2)->FriendlyKills == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeDuelLeaveTest, "SweepSnipe.Game.DuelPlayerLeaves", TestFlags)
bool FSweepSnipeDuelLeaveTest::RunTest(const FString& Parameters)
{
	FDuelRules Rules(Params());
	Rules.SetTeamSizes(1, 1);
	Rules.Start();
	Rules.Tick(3.5f);
	Rules.OnKill(0, 1);
	TestEqual(TEXT("Scored"), Rules.GetScore(0), 1);

	Rules.SetTeamSizes(1, 1);
	TestTrue(TEXT("The same count changes nothing"), Rules.GetPhase() == EDuelPhase::Playing);
	Rules.SetTeamSizes(1, 0);
	TestTrue(TEXT("Back to the lobby"), Rules.GetPhase() == EDuelPhase::Lobby);
	TestEqual(TEXT("Scores reset"), Rules.GetScore(0), 0);
	Rules.SetTeamSizes(1, 1);
	TestTrue(TEXT("Rejoining doesn't start anything"), Rules.GetPhase() == EDuelPhase::Lobby);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeLobbyTest, "SweepSnipe.Game.Lobby", TestFlags)
bool FSweepSnipeLobbyTest::RunTest(const FString& Parameters)
{
	SweepSnipeTests::FTestWorld Test(ASweepSnipeDuelGameMode::StaticClass());
	ASweepSnipeDuelGameMode* GameMode = Test.World->GetAuthGameMode<ASweepSnipeDuelGameMode>();
	const ASweepSnipeGameState* State = Test.World->GetGameState<ASweepSnipeGameState>();
	for (int32 Index = 0; Index < 2; ++Index)
	{
		APlayerStart* Start = Test.World->SpawnActor<APlayerStart>(FVector(Index * 2000.0 - 1000.0, 0.0, 100.0), FRotator::ZeroRotator);
		Start->PlayerStartTag = FName(*FString::Printf(TEXT("Slot%d"), Index));
	}
	auto Join = [&Test, GameMode]()
	{
		ASweepSnipePlayerController* Player = Test.World->SpawnActor<ASweepSnipePlayerController>();
		Player->Player = NewObject<UPlayer>(Player);
		GameMode->PostLogin(Player);
		return Player;
	};
	auto IsReady = [](const ASweepSnipePlayerController* Player) { return Player->GetPlayerState<ASweepSnipePlayerState>()->IsReady(); };

	ASweepSnipePlayerController* First = Join();
	auto IsHost = [](const ASweepSnipePlayerController* Player) { return Player->GetPlayerState<ASweepSnipePlayerState>()->IsHost(); };
	First->Server_SetReady(true);
	Test.Run(1.f);
	TestTrue(TEXT("Alone in the lobby, ready, without a pawn"), State->IsInLobby() && IsReady(First) && !First->GetPawn());
	ASweepSnipePlayerController* Second = Join();
	Test.Run(1.f);
	TestTrue(TEXT("Joining doesn't start the match"), State->IsInLobby() && !Second->GetPawn() && IsReady(First) && !IsReady(Second));
	TestTrue(TEXT("The other has a limited time now"), State->GetPhaseTimeLeft() > 0.f);
	TestTrue(TEXT("The first one here hosts"), IsHost(First) && !IsHost(Second));
	GameMode->RestartPlayer(Second);
	TestFalse(TEXT("Nobody spawns in the lobby"), Second->GetPawn() != nullptr);

	First->Server_SetReady(false);
	Second->Server_SetReady(true);
	Test.Run(0.1f);
	TestTrue(TEXT("Changing one's mind counts"), State->IsInLobby());
	First->Server_SetReady(true);
	Test.Run(0.1f);
	TestTrue(TEXT("Both ready: the match starts"), State->GetDuelPhase() == EDuelPhase::Countdown && First->GetPawn() && Second->GetPawn());
	First->Server_SetReady(false);
	TestTrue(TEXT("Too late to change anything"), IsReady(First));

	Second->Destroy();
	Test.Run(0.1f);
	TestTrue(TEXT("Leaving takes the other back to the lobby"), State->IsInLobby() && !First->GetPawn() && !IsReady(First));

	First->Server_SetReady(true);
	Second = Join();
	Second->Destroy();
	TestFalse(TEXT("Leaving the lobby: the other has to be ready again"), IsReady(First));

	Second = Join();
	First->Destroy();
	TestTrue(TEXT("The one left hosts"), IsHost(Second));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeMapChangeTest, "SweepSnipe.Game.MapChange", TestFlags)
bool FSweepSnipeMapChangeTest::RunTest(const FString& Parameters)
{
	// The players as they arrive on another map. The travel itself takes a server and clients.
	SweepSnipeTests::FTestWorld Test(ASweepSnipeDuelGameMode::StaticClass());
	ASweepSnipeDuelGameMode* GameMode = Test.World->GetAuthGameMode<ASweepSnipeDuelGameMode>();
	const ASweepSnipeGameState* State = Test.World->GetGameState<ASweepSnipeGameState>();
	AController* Players[2];
	auto StateOf = [&Players](int32 Index) { return Players[Index]->GetPlayerState<ASweepSnipePlayerState>(); };
	for (int32 Index = 0; Index < 2; ++Index)
	{
		APlayerStart* Start = Test.World->SpawnActor<APlayerStart>(FVector(Index * 2000.0 - 1000.0, 0.0, 100.0), FRotator::ZeroRotator);
		Start->PlayerStartTag = FName(*FString::Printf(TEXT("Slot%d"), Index));
		ASweepSnipePlayerController* Player = Test.World->SpawnActor<ASweepSnipePlayerController>();
		Player->Player = NewObject<UPlayer>(Test.World);
		GameMode->PostLogin(Player);
		Players[Index] = Player;
		StateOf(Index)->SetPlayerName(FString::Printf(TEXT("Player%d"), Index));
		StateOf(Index)->SetAccountId(FString::Printf(TEXT("Account%d"), Index));
		StateOf(Index)->SetRating(980 + Index);
		StateOf(Index)->SetRating(1000 + Index);
		TestFalse(TEXT("Joining isn't changing maps"), StateOf(Index)->IsChangingMap());
		StateOf(Index)->SetChangingMap(true);
	}
	auto SetReady = [&Players](int32 Index) { CastChecked<ASweepSnipePlayerController>(Players[Index])->Server_SetReady(true); };

	SetReady(0);
	TestFalse(TEXT("Nobody gets ready before they've loaded the map"), StateOf(0)->IsReady());

	// The second one first.
	for (const int32 Index : { 1, 0 })
	{
		const AController* Old = Players[Index];
		const int32 PlayerId = StateOf(Index)->GetPlayerId();
		GameMode->HandleSeamlessTravelPlayer(Players[Index]);
		const ASweepSnipePlayerState* Mine = StateOf(Index);
		if (!TestTrue(TEXT("A new controller, with a player state"), Players[Index] != Old && Mine))
		{
			return false;
		}
		TestFalse(TEXT("Loaded"), Mine->IsChangingMap());
		TestTrue(TEXT("Same place"), Mine->GetDuelSlot() == Index && Mine->GetTeam() == Index);
		TestEqual(TEXT("Same host"), Mine->IsHost(), Index == 0);
		TestEqual(TEXT("Same name"), Mine->GetPlayerName(), FString::Printf(TEXT("Player%d"), Index));
		TestEqual(TEXT("Same account"), Mine->GetAccountId(), FString::Printf(TEXT("Account%d"), Index));
		TestTrue(TEXT("Same rating"), Mine->GetRating() == 1000 + Index && Mine->GetRatingChange() == 20);
		TestEqual(TEXT("Same ID"), Mine->GetPlayerId(), PlayerId);
		TestEqual(TEXT("Nobody is counted twice"), GameMode->GetPlayers().Num(), 2);
		if (Index == 1)
		{
			SetReady(1);
			Test.Run(1.f);
			TestTrue(TEXT("The match waits for whoever is loading"), State->IsInLobby() && Mine->IsReady());
			TestEqual(TEXT("Without a time limit"), State->GetPhaseTimeLeft(), 0.f);
		}
	}
	Test.Run(0.1f);
	TestTrue(TEXT("Which starts once they're here"), State->GetPhaseTimeLeft() > 0.f);
	SetReady(0);
	Test.Run(0.1f);
	TestTrue(TEXT("Both ready: the match starts"), State->GetDuelPhase() == EDuelPhase::Countdown && Players[0]->GetPawn() && Players[1]->GetPawn());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeLobbyWaitTest, "SweepSnipe.Game.LobbyWait", TestFlags)
bool FSweepSnipeLobbyWaitTest::RunTest(const FString& Parameters)
{
	FDuelParams P = Params();
	P.ReadySeconds = 10.f;
	FDuelRules Rules(P);
	Rules.SetTeamSizes(1, 1);
	Rules.Tick(100.f);
	TestFalse(TEXT("No limit while nobody waits"), Rules.IsWaitOver());
	Rules.SetWaiting(true);
	Rules.Tick(6.f);
	Rules.SetWaiting(true);
	TestTrue(TEXT("Still waiting isn't waiting anew"), Rules.GetPhaseTimeLeft() < 5.f && !Rules.IsWaitOver());
	Rules.SetWaiting(false);
	Rules.Tick(6.f);
	TestFalse(TEXT("Called off"), Rules.IsWaitOver());
	Rules.SetWaiting(true);
	Rules.Tick(6.f);
	TestFalse(TEXT("The time starts over"), Rules.IsWaitOver());
	Rules.Tick(6.f);
	TestTrue(TEXT("Too long"), Rules.IsWaitOver() && Rules.GetPhase() == EDuelPhase::Lobby);
	TestTrue(TEXT("A match has its own times"), Rules.Start() && Rules.GetPhaseTimeLeft() == P.CountdownSeconds && !Rules.IsWaitOver());

	P.ReadySeconds = 0.f;
	FDuelRules Patient(P);
	Patient.SetTeamSizes(1, 1);
	Patient.SetWaiting(true);
	Patient.Tick(1000.f);
	TestFalse(TEXT("0 is no limit"), Patient.IsWaitOver());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeKillCountTest, "SweepSnipe.Game.KillCount", TestFlags)
bool FSweepSnipeKillCountTest::RunTest(const FString& Parameters)
{
	SweepSnipeTests::FTestWorld Test;
	AController* Players[3];
	ASweepSnipePlayerState* States[3];
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Players[Index] = Test.World->SpawnActor<ASweepSnipePlayerController>();
		States[Index] = Test.World->SpawnActor<ASweepSnipePlayerState>();
		Players[Index]->PlayerState = States[Index];
	}
	auto Kda = [&States](int32 Index) { return FString::Printf(TEXT("%d/%d/%d"), States[Index]->GetKills(), States[Index]->GetDeaths(), States[Index]->GetAssists()); };

	UVitalsComponent* Vitals = Test.Dummy(FVector::ZeroVector)->FindComponentByClass<UVitalsComponent>();
	auto Hit = [Vitals](EDamageSection Section, AController* Shooter) { Vitals->ApplyHit(Section, 1.f, Shooter, FVector::ZeroVector, FVector::ForwardVector); };
	Hit(EDamageSection::Limb, Players[2]);
	Hit(EDamageSection::Head, Players[1]);
	TestTrue(TEXT("Both hurt the target"), Vitals->IsDead() && Vitals->GetAttackers() == TArray<AController*>({ Players[2], Players[1] }));
	ASweepSnipePlayerState::CountKill(Players[0], Players[1], Vitals->GetAttackers());
	TestEqual(TEXT("Victim"), Kda(0), FString(TEXT("0/1/0")));
	TestEqual(TEXT("Killer, with no assist for their own kill"), Kda(1), FString(TEXT("1/0/0")));
	TestEqual(TEXT("Assist"), Kda(2), FString(TEXT("0/0/1")));

	ASweepSnipePlayerState::CountKill(Players[0], Players[0], TArray<AController*>({ Players[0] }));
	TestEqual(TEXT("Your own doing is only a death"), Kda(0), FString(TEXT("0/2/0")));
	ASweepSnipePlayerState::CountKill(nullptr, nullptr, {});
	States[0]->ResetScores();
	TestEqual(TEXT("Reset"), Kda(0), FString(TEXT("0/0/0")));

	Vitals->ResetVitals();
	TestTrue(TEXT("A new life forgets"), Vitals->GetAttackers().IsEmpty());
	Hit(EDamageSection::Limb, Players[2]);
	Test.Run(1.f);
	TestEqual(TEXT("Still hurt"), Vitals->GetAttackers().Num(), 1);
	Test.Run(15.f);
	TestTrue(TEXT("Full recovery forgets"), Vitals->GetAttackers().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeFallTest, "SweepSnipe.Game.FallOffMap", TestFlags)
bool FSweepSnipeFallTest::RunTest(const FString& Parameters)
{
	SweepSnipeTests::FTestWorld Test;
	Test.World->GetWorldSettings()->KillZ = -2500.f;
	auto Spawn = [&Test](double X)
	{
		ASweepSnipeCharacter* Character = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(X, 0.0, 100.0), FRotator::ZeroRotator);
		Test.World->SpawnActor<ASweepSnipePlayerController>()->Possess(Character);
		return Character;
	};
	ASweepSnipeCharacter* Faller = Spawn(0.0);
	ASweepSnipeCharacter* Shooter = Spawn(500.0);
	UVitalsComponent* Vitals = Faller->GetVitals();
	int32 Deaths = 0;
	AController* Killer = nullptr;
	Vitals->OnDeath.AddLambda([&](AController* By) { ++Deaths; Killer = By; });
	auto Fall = [&]()
	{
		Faller->SetActorLocation(FVector(0.0, 0.0, -2600.0));
		Faller->CheckStillInWorld();
		Faller->CheckStillInWorld();
	};

	Fall();
	TestTrue(TEXT("Falling off kills, and leaves the player there to respawn"), IsValid(Faller) && Vitals->IsDead());
	TestEqual(TEXT("Once"), Deaths, 1);
	TestNull(TEXT("Nobody's kill"), Killer);

	Vitals->ResetVitals();
	Vitals->ApplyHit(EDamageSection::Body, 1.f, Shooter->GetController(), FVector::ZeroVector, FVector::ForwardVector);
	Fall();
	TestTrue(TEXT("Hurt first, it's whoever did it"), Killer == Shooter->GetController());
	TestTrue(TEXT("With what they did it with"), Vitals->GetDeathBlow().Weapon == EWeaponKind::Rifle);

	Vitals->ResetVitals();
	Fall();
	TestNull(TEXT("Not after recovering"), Killer);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeDuelSpawnTest, "SweepSnipe.Game.DuelSpawns", TestFlags)
bool FSweepSnipeDuelSpawnTest::RunTest(const FString& Parameters)
{
	SweepSnipeTests::FTestWorld Test(ASweepSnipeDuelGameMode::StaticClass());
	ASweepSnipeDuelGameMode* GameMode = Test.World->GetAuthGameMode<ASweepSnipeDuelGameMode>();
	const ASweepSnipeGameState* State = Test.World->GetGameState<ASweepSnipeGameState>();
	APlayerStart* Starts[2];
	for (int32 Index = 0; Index < 2; ++Index)
	{
		Starts[Index] = Test.World->SpawnActor<APlayerStart>(FVector(Index * 2000.0 - 1000.0, 0.0, 100.0), FRotator::ZeroRotator);
		Starts[Index]->PlayerStartTag = FName(*FString::Printf(TEXT("Slot%d"), Index));
	}
	ASweepSnipePlayerController* Players[2];
	for (int32 Index = 0; Index < 2; ++Index)
	{
		Players[Index] = Test.World->SpawnActor<ASweepSnipePlayerController>();
		Players[Index]->Player = NewObject<UPlayer>(Players[Index]);
		Players[Index]->StartSpot = Starts[1 - Index]; // Logging in picks one at random; here, always the wrong one.
		GameMode->PostLogin(Players[Index]);
	}
	APlayerStart* Respawns[3];
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Respawns[Index] = Test.World->SpawnActor<APlayerStart>(FVector(Index * 4500.0 - 4500.0, 3000.0, 100.0), FRotator::ZeroRotator);
		Respawns[Index]->PlayerStartTag = TEXT("Respawn");
	}
	auto IsAt = [&Players](int32 Player, const APlayerStart* Start)
	{
		const APawn* Pawn = Players[Player]->GetPawn();
		return Pawn && FVector::Dist2D(Pawn->GetActorLocation(), Start->GetActorLocation()) < 100.0;
	};
	auto IsAlive = [&Players](int32 Player)
	{
		const ASweepSnipeCharacter* Character = Cast<ASweepSnipeCharacter>(Players[Player]->GetPawn());
		return Character && !Character->GetVitals()->IsDead();
	};
	auto Kill = [&Players](int32 Victim)
	{
		CastChecked<ASweepSnipeCharacter>(Players[Victim]->GetPawn())->GetVitals()->ApplyBlast(0.f, true, Players[1 - Victim], FVector::ZeroVector, FVector::ForwardVector, EWeaponKind::Grenade);
	};
	auto RunUntil = [&Test, State](EDuelPhase Phase)
	{
		for (float Time = 0.f; Time < 30.f && State->GetDuelPhase() != Phase; Time += 0.1f)
		{
			Test.Run(0.1f);
		}
		return State->GetDuelPhase() == Phase;
	};

	StartMatch(Test, Players);
	TestTrue(TEXT("The match starts with both at their own ends"), IsAt(0, Starts[0]) && IsAt(1, Starts[1]));
	if (!TestTrue(TEXT("Match starts"), RunUntil(EDuelPhase::Playing)))
	{
		return false;
	}

	// The killer stands at one respawn point and the victim dies at another.
	const float RespawnSeconds = USweepSnipeSettings::Get().RespawnSeconds;
	Players[1]->GetPawn()->SetActorLocation(Respawns[0]->GetActorLocation());
	Players[0]->GetPawn()->SetActorLocation(Respawns[2]->GetActorLocation());
	const APawn* Killer = Players[1]->GetPawn();
	FHudState Hud;
	Kill(0);
	TestTrue(TEXT("Play goes on"), State->GetDuelPhase() == EDuelPhase::Playing);
	Hud.Update(*Players[0]);
	Test.Run(RespawnSeconds - 0.5f);
	Hud.Update(*Players[0]);
	TestEqual(TEXT("The dead see how long is left"), Hud.Message.ToString(), FString(TEXT("Respawning in 1")));
	TestFalse(TEXT("Dead for a while"), IsAlive(0));
	Test.Run(1.f);
	TestTrue(TEXT("Back, away from the killer and the death"), IsAlive(0) && IsAt(0, Respawns[1]));
	TestTrue(TEXT("The killer isn't moved"), Players[1]->GetPawn() == Killer && IsAt(1, Respawns[0]));

	// Someone on every respawn point: the starting points are the reserve.
	Players[0]->GetPawn()->SetActorLocation(FVector(0.0, -3000.0, 100.0));
	for (const APlayerStart* Respawn : Respawns)
	{
		Test.Dummy(Respawn->GetActorLocation() - FVector(0.0, 0.0, 91.0));
	}
	Kill(0);
	Test.Run(RespawnSeconds + 0.5f);
	TestTrue(TEXT("Every respawn point is taken"), IsAlive(0) && (IsAt(0, Starts[0]) || IsAt(0, Starts[1])));

	// The next match starts at the ends again.
	while (State->GetDuelPhase() == EDuelPhase::Playing && IsAlive(0))
	{
		Kill(0);
		Test.Run(RespawnSeconds + 0.5f);
	}
	TestTrue(TEXT("Match over"), State->GetDuelPhase() == EDuelPhase::MatchOver);
	TestFalse(TEXT("The last one killed stays dead"), IsAlive(0));
	TestTrue(TEXT("Lobby"), RunUntil(EDuelPhase::Lobby));
	TestTrue(TEXT("Nobody is left in the level"), !Players[0]->GetPawn() && !Players[1]->GetPawn());
	StartMatch(Test, Players);
	TestTrue(TEXT("It starts with both at their own ends"), IsAt(0, Starts[0]) && IsAt(1, Starts[1]));

	// Leaving while the result shows: whoever is left goes to the lobby at once, and isn't respawned.
	RunUntil(EDuelPhase::Playing);
	while (State->GetDuelPhase() == EDuelPhase::Playing && IsAlive(0))
	{
		Kill(0);
		Test.Run(RespawnSeconds + 0.5f);
	}
	Players[1]->Destroy();
	Test.Run(RespawnSeconds + 0.5f);
	TestTrue(TEXT("Alone in the lobby"), State->IsInLobby() && !Players[0]->GetPawn());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeServerMessageTest, "SweepSnipe.Game.ServerMessages", TestFlags)
bool FSweepSnipeServerMessageTest::RunTest(const FString& Parameters)
{
	SweepSnipeTests::FTestWorld Test(ASweepSnipeDuelGameMode::StaticClass());
	ASweepSnipeDuelGameMode* GameMode = Test.World->GetAuthGameMode<ASweepSnipeDuelGameMode>();
	ASweepSnipeGameState* State = Test.World->GetGameState<ASweepSnipeGameState>();
	ASweepSnipePlayerController* Players[2];
	const TCHAR* Names[2] = { TEXT("Ann"), TEXT("{0} Bob") }; // A name isn't a format.
	for (int32 Index = 0; Index < 2; ++Index)
	{
		APlayerStart* Start = Test.World->SpawnActor<APlayerStart>(FVector(Index * 2000.0 - 1000.0, 0.0, 100.0), FRotator::ZeroRotator);
		Start->PlayerStartTag = FName(*FString::Printf(TEXT("Slot%d"), Index));
		Players[Index] = Test.World->SpawnActor<ASweepSnipePlayerController>();
		Players[Index]->Player = NewObject<UPlayer>(Players[Index]);
		GameMode->ChangeName(Players[Index], Names[Index], false);
		GameMode->PostLogin(Players[Index]);
	}
	FHudState Hud;
	auto Shown = [&Hud, &Players]()
	{
		Hud.Update(*Players[0]);
		return FString::JoinBy(Hud.Notices, TEXT("|"), [](const FHudState::FNotice& Notice) { return Notice.Text.ToString(); });
	};
	TestEqual(TEXT("Joining"), Shown(), FString(TEXT("Ann has joined the match|{0} Bob has joined the match")));
	Test.Run(3.f);
	Players[1]->Destroy();
	TestEqual(TEXT("Leaving, below the others"), Shown(), FString(TEXT("Ann has joined the match|{0} Bob has joined the match|{0} Bob has left the match")));
	Test.Run(2.5f);
	Shown();
	TestTrue(TEXT("The old fade first"), Hud.Notices.Num() == 3 && Hud.Notices[0].Opacity < 1.f && Hud.Notices[2].Opacity == 1.f);
	Test.Run(1.f);
	TestEqual(TEXT("And go"), Shown(), FString(TEXT("{0} Bob has left the match")));
	Test.Run(3.f);
	TestEqual(TEXT("None left"), Shown(), FString());

	for (int32 Index = 0; Index < 7; ++Index)
	{
		State->Multicast_ServerMessage(FText::AsNumber(Index));
	}
	TestEqual(TEXT("Only the latest"), Shown(), FString(TEXT("2|3|4|5|6")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeFullMatchTest, "SweepSnipe.Game.FullMatch", TestFlags)
bool FSweepSnipeFullMatchTest::RunTest(const FString& Parameters)
{
	SweepSnipeTests::FTestWorld Test(ASweepSnipeDuelGameMode::StaticClass());
	ASweepSnipeDuelGameMode* GameMode = Test.World->GetAuthGameMode<ASweepSnipeDuelGameMode>();
	const ASweepSnipeGameState* State = Test.World->GetGameState<ASweepSnipeGameState>();
	if (!TestNotNull(TEXT("Game mode"), GameMode) || !TestNotNull(TEXT("Game state"), State))
	{
		return false;
	}

	ASweepSnipePlayerController* Players[2];
	for (int32 Index = 0; Index < 2; ++Index)
	{
		APlayerStart* Start = Test.World->SpawnActor<APlayerStart>(FVector(Index * 2000.0 - 1000.0, 0.0, 100.0), FRotator::ZeroRotator);
		Start->PlayerStartTag = FName(*FString::Printf(TEXT("Slot%d"), Index));
		Players[Index] = Test.World->SpawnActor<ASweepSnipePlayerController>();
		Players[Index]->Player = NewObject<UPlayer>(Players[Index]); // Logging in needs one; this one has no screen or connection.
		GameMode->PostLogin(Players[Index]);
	}

	auto RunUntil = [&Test, State](EDuelPhase Phase)
	{
		for (float Time = 0.f; Time < 30.f && State->GetDuelPhase() != Phase; Time += 0.1f)
		{
			Test.Run(0.1f);
		}
		return State->GetDuelPhase() == Phase;
	};
	auto Kda = [&Players](int32 Index)
	{
		const ASweepSnipePlayerState* Player = Players[Index]->GetPlayerState<ASweepSnipePlayerState>();
		return FString::Printf(TEXT("%d/%d/%d"), Player->GetKills(), Player->GetDeaths(), Player->GetAssists());
	};
	auto VitalsOf = [&Players](int32 Index)
	{
		const ASweepSnipeCharacter* Character = Cast<ASweepSnipeCharacter>(Players[Index]->GetPawn());
		return Character ? Character->GetVitals() : nullptr;
	};
	// Killer hurts Victim and one of them then finishes Victim off, once Victim is alive and the match is on.
	auto PlayKill = [&](int32 Victim, int32 Killer)
	{
		if (!TestTrue(TEXT("Match is on"), RunUntil(EDuelPhase::Playing)))
		{
			return false;
		}
		for (float Time = 0.f; Time < 10.f && (!VitalsOf(Victim) || VitalsOf(Victim)->IsDead()); Time += 0.1f)
		{
			Test.Run(0.1f);
		}
		if (!TestTrue(TEXT("Victim is alive"), VitalsOf(Victim) && !VitalsOf(Victim)->IsDead()))
		{
			return false;
		}
		VitalsOf(Victim)->ApplyHit(EDamageSection::Limb, 1.f, Players[1 - Victim], FVector::ZeroVector, FVector::ForwardVector);
		VitalsOf(Victim)->ApplyBlast(0.f, true, Players[Killer], FVector::ZeroVector, FVector::ForwardVector, EWeaponKind::Grenade);
		return true;
	};

	StartMatch(Test, Players);
	// Player 1 kills themselves, which is an assist for player 0. Then each scores, and player 1 goes on to win.
	const int32 KillsToWin = State->GetKillsToWin();
	if (!PlayKill(1, 1) || !PlayKill(1, 0))
	{
		return false;
	}
	for (int32 Kill = 0; Kill < KillsToWin; ++Kill)
	{
		TestTrue(TEXT("Match isn't over early"), State->GetDuelPhase() != EDuelPhase::MatchOver);
		if (!PlayKill(0, 1))
		{
			return false;
		}
	}
	TestTrue(TEXT("Match over"), State->GetDuelPhase() == EDuelPhase::MatchOver);
	TestEqual(TEXT("Winner"), State->GetWinnerTeam(), 1);
	TestEqual(TEXT("Loser's scores stay up"), Kda(0), FString::Printf(TEXT("1/%d/1"), KillsToWin));
	TestEqual(TEXT("Winner's scores stay up"), Kda(1), FString::Printf(TEXT("%d/2/0"), KillsToWin));

	for (int32 Index = 0; Index < 2; ++Index)
	{
		FHudState Hud;
		Hud.Update(*Players[Index]);
		TestTrue(TEXT("Your score bar is on top, ahead or behind"), Hud.Scores[0].bMine && !Hud.Scores[1].bMine);
		TestEqual(TEXT("Your kills"), Hud.Scores[0].Kills, Index == 0 ? 1 : KillsToWin);
		TestEqual(TEXT("Their kills"), Hud.Scores[1].Kills, Index == 0 ? KillsToWin : 1);
	}

	TestTrue(TEXT("Lobby"), RunUntil(EDuelPhase::Lobby));
	const FDuelResult& Result = State->GetLastResult();
	TestTrue(TEXT("The lobby still knows who won"), Result.IsSet() && Result.Winner == Players[1]->PlayerState->GetPlayerName() && Result.WinnerKills == KillsToWin && Result.LoserKills == 1);
	StartMatch(Test, Players);
	TestFalse(TEXT("Until another match begins"), Result.IsSet());
	TestEqual(TEXT("No winner yet"), State->GetWinnerTeam(), int32(INDEX_NONE));
	TestEqual(TEXT("Loser starts from nothing"), Kda(0), FString(TEXT("0/0/0")));
	TestEqual(TEXT("Winner starts from nothing"), Kda(1), FString(TEXT("0/0/0")));

	if (!PlayKill(1, 0))
	{
		return false;
	}
	TestTrue(TEXT("One kill doesn't win the new match"), State->GetDuelPhase() == EDuelPhase::Playing);
	TestEqual(TEXT("Counts from nothing"), Kda(0) + TEXT(" ") + Kda(1), FString(TEXT("1/0/0 0/1/0")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeVoiceWhileDeadTest, "SweepSnipe.Voice.WhileDead", TestFlags)
bool FSweepSnipeVoiceWhileDeadTest::RunTest(const FString& Parameters)
{
	SweepSnipeTests::FTestWorld Test(ASweepSnipeDuelGameMode::StaticClass());
	ASweepSnipeDuelGameMode* GameMode = Test.World->GetAuthGameMode<ASweepSnipeDuelGameMode>();
	const ASweepSnipeGameState* State = Test.World->GetGameState<ASweepSnipeGameState>();
	const float Range = USweepSnipeSettings::Get().VoiceRangeMetres * 100.f;
	ASweepSnipePlayerController* Players[2];
	for (int32 Index = 0; Index < 2; ++Index)
	{
		APlayerStart* Start = Test.World->SpawnActor<APlayerStart>(FVector(Index * Range * 0.5, 0.0, 100.0), FRotator::ZeroRotator);
		Start->PlayerStartTag = FName(*FString::Printf(TEXT("Slot%d"), Index));
		Players[Index] = Test.World->SpawnActor<ASweepSnipePlayerController>();
		Players[Index]->Player = NewObject<UPlayer>(Players[Index]);
		Players[Index]->PlayerState->SetUniqueId(FUniqueNetIdRepl(UOnlineEngineInterface::Get()->CreateUniquePlayerIdWrapper(FString::Printf(TEXT("Player%d"), Index))));
		GameMode->PostLogin(Players[Index]);
		Players[Index]->Server_SetHearsVoice_Implementation(true);
	}
	// What the server asks for each packet.
	auto Hears = [&Players](int32 Listener) { return !Players[Listener]->IsPlayerMuted(*Players[1 - Listener]->PlayerState->GetUniqueId()); };

	StartMatch(Test, Players);
	for (float Time = 0.f; Time < 30.f && State->GetDuelPhase() != EDuelPhase::Playing; Time += 0.1f)
	{
		Test.Run(0.1f);
	}
	if (!TestTrue(TEXT("Match starts"), State->GetDuelPhase() == EDuelPhase::Playing && Players[0]->GetPawn() && Players[1]->GetPawn()))
	{
		return false;
	}
	TestTrue(TEXT("Alive and close, both hear"), Hears(0) && Hears(1));

	const UVitalsComponent* Vitals = CastChecked<ASweepSnipeCharacter>(Players[0]->GetPawn())->GetVitals();
	CastChecked<ASweepSnipeCharacter>(Players[0]->GetPawn())->GetVitals()->ApplyBlast(0.f, true, Players[1], FVector::ZeroVector, FVector::ForwardVector, EWeaponKind::Grenade);
	const float RespawnSeconds = USweepSnipeSettings::Get().RespawnSeconds;
	TestTrue(TEXT("Dead"), Vitals->IsDead());
	TestTrue(TEXT("The dead hear, and are heard"), Hears(0) && Hears(1));
	Test.Run(RespawnSeconds - 0.5f);
	TestTrue(TEXT("Until they respawn"), Vitals->IsDead() && Hears(0) && Hears(1));
	Players[1]->GetPawn()->SetActorLocation(FVector(Range * 2.0, 0.0, 100.0));
	TestFalse(TEXT("But no further than the living"), Hears(0) || Hears(1));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

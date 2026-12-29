// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/VitalsComponent.h"
#include "Engine/Player.h"
#include "Game/DuelRules.h"
#include "Game/SweepSnipeDuelGameMode.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/PlayerStart.h"
#include "Misc/AutomationTest.h"
#include "Net/OnlineEngineInterface.h"
#include "Player/SweepSnipeCharacter.h"
#include "Player/SweepSnipePlayerController.h"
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
	Rules.SetPlayerCount(1);
	TestFalse(TEXT("One player can't start"), Rules.Start());
	Rules.SetPlayerCount(2);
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
	Rules.SetPlayerCount(2);
	Rules.Start();
	auto Trade = [&Rules]() { return Rules.OnKill(0, 1) && Rules.OnKill(1, 0, true); };
	Rules.Tick(10.f);
	TestTrue(TEXT("Both count"), Trade() && Rules.GetScore(0) == 1 && Rules.GetScore(1) == 1);
	TestTrue(TEXT("Both reach the target"), Trade() && Rules.GetScore(0) == 2 && Rules.GetScore(1) == 2);
	TestTrue(TEXT("Nobody wins yet"), Rules.GetPhase() == EDuelPhase::Playing && Rules.GetWinner() == INDEX_NONE);
	TestTrue(TEXT("The next kill decides it"), Rules.OnKill(1, 0) && Rules.GetPhase() == EDuelPhase::MatchOver && Rules.GetWinner() == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeDuelLeaveTest, "SweepSnipe.Game.DuelPlayerLeaves", TestFlags)
bool FSweepSnipeDuelLeaveTest::RunTest(const FString& Parameters)
{
	FDuelRules Rules(Params());
	Rules.SetPlayerCount(2);
	Rules.Start();
	Rules.Tick(3.5f);
	Rules.OnKill(0, 1);
	TestEqual(TEXT("Scored"), Rules.GetScore(0), 1);

	Rules.SetPlayerCount(2);
	TestTrue(TEXT("The same count changes nothing"), Rules.GetPhase() == EDuelPhase::Playing);
	Rules.SetPlayerCount(1);
	TestTrue(TEXT("Back to the lobby"), Rules.GetPhase() == EDuelPhase::Lobby);
	TestEqual(TEXT("Scores reset"), Rules.GetScore(0), 0);
	Rules.SetPlayerCount(2);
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
		TestEqual(TEXT("Same place"), Mine->GetDuelSlot(), Index);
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
	Rules.SetPlayerCount(2);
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
	Patient.SetPlayerCount(2);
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
	TestEqual(TEXT("Winner"), State->GetWinnerSlot(), 1);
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
	TestEqual(TEXT("No winner yet"), State->GetWinnerSlot(), int32(INDEX_NONE));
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

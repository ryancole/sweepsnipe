// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/VitalsComponent.h"
#include "Game/DuelRules.h"
#include "Game/SweepSnipeGameState.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "Misc/AutomationTest.h"
#include "Online/JoinCode.h"
#include "Player/SweepSnipePlayerController.h"
#include "Tests/TestWorld.h"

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
		P.RoundOverSeconds = 2.f;
		P.MatchOverSeconds = 5.f;
		return P;
	}
}

using namespace SweepSnipeDuelTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeJoinAddressTest, "SweepSnipe.Game.JoinAddress", TestFlags)
bool FSweepSnipeJoinAddressTest::RunTest(const FString& Parameters)
{
	auto Normalized = [](const TCHAR* Input)
	{
		FString Address;
		return USweepSnipeTravelSubsystem::NormalizeAddress(Input, Address) ? Address : FString(TEXT("invalid"));
	};
	TestEqual(TEXT("Default port, spaces trimmed"), Normalized(TEXT(" 192.168.1.20 ")), FString(TEXT("192.168.1.20:7777")));
	TestEqual(TEXT("Own port"), Normalized(TEXT("localhost:7778")), FString(TEXT("localhost:7778")));
	for (const TCHAR* Bad : { TEXT(""), TEXT(":7777"), TEXT("host:"), TEXT("host:0"), TEXT("host:99999"), TEXT("a:1:2"), TEXT("/Game/Maps/Drydock"), TEXT("host?listen"), TEXT("two words") })
	{
		TestEqual(FString::Printf(TEXT("Rejects '%s'"), Bad), Normalized(Bad), FString(TEXT("invalid")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeJoinCodeTest, "SweepSnipe.Game.JoinCode", TestFlags)
bool FSweepSnipeJoinCodeTest::RunTest(const FString& Parameters)
{
	constexpr uint64 Prefix = 0x0186000000000000ull;
	int32 TyposCaught = 0;
	int32 Typos = 0;
	for (const uint32 Low : { 1u, 0x0B4DF00Du, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFFu })
	{
		const FString Code = JoinCode::FromLobby(Prefix | Low);
		uint64 Lobby = 0;
		TestTrue(*FString::Printf(TEXT("%s reads back"), *Code), Code.Len() == 9 && JoinCode::ToLobby(Code, Lobby) && Lobby == (Prefix | Low));
		Lobby = 0;
		TestTrue(TEXT("Lower case, no dash, spaces"), JoinCode::ToLobby(TEXT(" ") + Code.ToLower().Replace(TEXT("-"), TEXT("")) + TEXT(" "), Lobby) && Lobby == (Prefix | Low));
		for (int32 Index = 0; Index < Code.Len(); ++Index)
		{
			if (Code[Index] != TEXT('-'))
			{
				FString Typo = Code;
				Typo[Index] = Typo[Index] == TEXT('7') ? TEXT('8') : TEXT('7');
				++Typos;
				TyposCaught += JoinCode::ToLobby(Typo, Lobby) ? 0 : 1;
			}
		}
	}
	TestTrue(TEXT("Nearly every typo is caught"), TyposCaught >= Typos - 2);

	uint64 Lobby = 0;
	for (const TCHAR* Bad : { TEXT(""), TEXT("ABCD"), TEXT("192.168.1.20"), TEXT("localhost:7777"), TEXT("7K3M-Q2XP-7K3M"), TEXT("0OI1-0OI1") })
	{
		TestFalse(*FString::Printf(TEXT("'%s' isn't a code"), Bad), JoinCode::ToLobby(Bad, Lobby));
	}
	TestTrue(TEXT("A player's id has no code"), JoinCode::FromLobby(76561197960287930ull).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeDuelFlowTest, "SweepSnipe.Game.DuelFlow", TestFlags)
bool FSweepSnipeDuelFlowTest::RunTest(const FString& Parameters)
{
	FDuelRules Rules(Params());
	TestTrue(TEXT("Starts waiting"), Rules.GetPhase() == EDuelPhase::WaitingForPlayers);
	TestTrue(TEXT("Warm-up allows firing"), Rules.IsCombatAllowed());
	TestFalse(TEXT("One player: nothing starts"), Rules.SetPlayerCount(1));
	TestFalse(TEXT("Warm-up kills don't count"), Rules.OnKill(0, 1));

	TestTrue(TEXT("Second player: respawn both"), Rules.SetPlayerCount(2));
	TestTrue(TEXT("Countdown"), Rules.GetPhase() == EDuelPhase::Countdown);
	TestFalse(TEXT("No firing in the countdown"), Rules.IsCombatAllowed());
	TestFalse(TEXT("Countdown kills don't count"), Rules.OnKill(0, 1));
	TestFalse(TEXT("Still counting down"), Rules.Tick(2.f));
	TestFalse(TEXT("Countdown ends without a respawn"), Rules.Tick(1.5f));
	TestTrue(TEXT("Playing"), Rules.GetPhase() == EDuelPhase::Playing);
	TestTrue(TEXT("Firing allowed"), Rules.IsCombatAllowed());

	TestTrue(TEXT("Kill counts"), Rules.OnKill(1, 0));
	TestEqual(TEXT("Slot 1 scored"), Rules.GetScore(1), 1);
	TestTrue(TEXT("Round over"), Rules.GetPhase() == EDuelPhase::RoundOver);
	TestFalse(TEXT("A second kill in the same round doesn't count"), Rules.OnKill(0, 1));
	TestEqual(TEXT("Slot 0 still 0"), Rules.GetScore(0), 0);
	TestTrue(TEXT("Round over ends with a respawn"), Rules.Tick(2.5f));
	TestTrue(TEXT("Next countdown"), Rules.GetPhase() == EDuelPhase::Countdown);
	Rules.Tick(3.5f);

	// A death nobody scores (the victim's own doing) ends the round without a point.
	TestTrue(TEXT("Unscored death ends the round"), Rules.OnKill(INDEX_NONE, 1));
	TestEqual(TEXT("No point for slot 0"), Rules.GetScore(0), 0);
	TestEqual(TEXT("No point for slot 1"), Rules.GetScore(1), 1);
	Rules.Tick(2.5f);
	Rules.Tick(3.5f);

	TestTrue(TEXT("Winning kill"), Rules.OnKill(1, 0));
	TestTrue(TEXT("Match over"), Rules.GetPhase() == EDuelPhase::MatchOver);
	TestEqual(TEXT("Winner"), Rules.GetWinner(), 1);
	TestFalse(TEXT("Result still showing"), Rules.Tick(4.f));
	TestTrue(TEXT("New match respawns both"), Rules.Tick(1.5f));
	TestTrue(TEXT("New match counts down"), Rules.GetPhase() == EDuelPhase::Countdown);
	TestEqual(TEXT("Scores reset"), Rules.GetScore(0) + Rules.GetScore(1), 0);
	TestEqual(TEXT("No winner"), Rules.GetWinner(), int32(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeDuelLeaveTest, "SweepSnipe.Game.DuelPlayerLeaves", TestFlags)
bool FSweepSnipeDuelLeaveTest::RunTest(const FString& Parameters)
{
	FDuelRules Rules(Params());
	Rules.SetPlayerCount(2);
	Rules.Tick(3.5f);
	Rules.OnKill(0, 1);
	TestEqual(TEXT("Scored"), Rules.GetScore(0), 1);

	Rules.SetPlayerCount(1);
	TestTrue(TEXT("Back to waiting"), Rules.GetPhase() == EDuelPhase::WaitingForPlayers);
	TestEqual(TEXT("Scores reset"), Rules.GetScore(0), 0);
	TestFalse(TEXT("Waiting doesn't time out"), Rules.Tick(100.f));
	TestTrue(TEXT("Rejoin starts a new match"), Rules.SetPlayerCount(2));
	TestFalse(TEXT("A count change mid-match doesn't restart it"), Rules.SetPlayerCount(2));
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

#endif // WITH_DEV_AUTOMATION_TESTS

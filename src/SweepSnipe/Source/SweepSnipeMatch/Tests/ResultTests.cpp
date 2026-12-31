// Copyright Epic Games, Inc. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Bot/SweepSnipeBotController.h"
#include "Combat/VitalsComponent.h"
#include "Engine/Player.h"
#include "Game/MatchedPlayers.h"
#include "Game/MatchRecord.h"
#include "Game/SweepSnipeDuelGameMode.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Online/RatingReader.h"
#include "Online/ReplayUploader.h"
#include "Online/ResultReporter.h"
#include "Player/SweepSnipeCharacter.h"
#include "Player/SweepSnipePlayerController.h"
#include "Replay/MatchReplay.h"
#include "Settings/SweepSnipeMatchSettings.h"
#include "Tests/TestWorld.h"
#include "Weapons/SniperRifleComponent.h"

#if WITH_EDITOR
#include "HttpPath.h"
#include "HttpServerModule.h"
#include "HttpServerRequest.h"
#include "HttpServerResponse.h"
#include "IHttpRouter.h"
#endif

using namespace SweepSnipe;

namespace SweepSnipeResultTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** The match service's tests read the same result and check the same signature, with the same key (StatsTests.cs). */
	const TCHAR* SigningKey = TEXT("B3E083823F51170DC52D221D03D6C12C84EFAB9810C3C25F853753C6F7CAD3F2");
	const TCHAR* Json = TEXT("{\"id\":\"0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c11\",\"mode\":\"Duel\",\"map\":\"Drydock\",\"seconds\":312,\"killsToWin\":2,\"endedBy\":\"score\",\"rated\":true,\"players\":[")
		TEXT("{\"slot\":0,\"team\":0,\"account\":\"76561198000000001\",\"won\":true,\"kills\":2,\"friendlyKills\":0,\"deaths\":1,\"rifleKills\":1,\"headshotKills\":1,\"grenadeKills\":0,\"rocketKills\":0,\"meleeKills\":1,\"shotsFired\":3,\"shotsHit\":1},")
		TEXT("{\"slot\":1,\"team\":1,\"account\":\"76561198000000002\",\"won\":false,\"kills\":1,\"friendlyKills\":0,\"deaths\":2,\"rifleKills\":0,\"headshotKills\":0,\"grenadeKills\":0,\"rocketKills\":1,\"meleeKills\":0,\"shotsFired\":0,\"shotsHit\":0}]}");
	const TCHAR* Signature = TEXT("AA1C3D719E8118567D2E582DC358E65582082700");

	/** A duel between two people with accounts, or one and a bot in slot 0. */
	struct FDuel
	{
		SweepSnipeTests::FTestWorld Test{ ASweepSnipeDuelGameMode::StaticClass() };
		ASweepSnipeDuelGameMode* GameMode = Test.World->GetAuthGameMode<ASweepSnipeDuelGameMode>();
		const ASweepSnipeGameState* State = Test.World->GetGameState<ASweepSnipeGameState>();
		AController* Players[2] = {};
		TArray<FMatchRecord> Records;
		int32 NextShot = 1;

		explicit FDuel(bool bBot = false)
		{
			GameMode->OnMatchRecorded.AddLambda([this](const FMatchRecord& Record) { Records.Add(Record); });
			for (int32 Index = 0; Index < 2; ++Index)
			{
				APlayerStart* Start = Test.World->SpawnActor<APlayerStart>(FVector(Index * 2000.0 - 1000.0, 0.0, 100.0), FRotator::ZeroRotator);
				Start->PlayerStartTag = FName(*FString::Printf(TEXT("Slot%d"), Index));
			}
			if (bBot)
			{
				// Without a way to find its way around, the game mode wouldn't add one itself.
				GameMode->SetBots(TEXT("1v0"), EBotDifficulty::Hard);
				ASweepSnipeBotController* Bot = Test.World->SpawnActor<ASweepSnipeBotController>();
				Bot->SetDifficulty(EBotDifficulty::Hard);
				Bot->GetPlayerState<ASweepSnipePlayerState>()->SetTeam(0);
				Bot->GetPlayerState<ASweepSnipePlayerState>()->SetDuelSlot(0);
				Players[0] = Bot;
			}
			for (int32 Index = bBot ? 1 : 0; Index < 2; ++Index)
			{
				Players[Index] = Join();
				StateOf(Index)->SetAccountId(FString::Printf(TEXT("7656119800000000%d"), Index + 1));
			}
		}

		ASweepSnipePlayerController* Join()
		{
			ASweepSnipePlayerController* Player = Test.World->SpawnActor<ASweepSnipePlayerController>();
			Player->Player = NewObject<UPlayer>(Player);
			GameMode->PostLogin(Player);
			return Player;
		}

		ASweepSnipePlayerState* StateOf(int32 Player) const { return Players[Player]->GetPlayerState<ASweepSnipePlayerState>(); }
		USniperRifleComponent* RifleOf(int32 Player) const { return Players[Player]->GetPawn()->FindComponentByClass<USniperRifleComponent>(); }

		/** Both get ready, and it runs until play begins. */
		bool Start()
		{
			for (AController* Player : Players)
			{
				if (ASweepSnipePlayerController* Human = Cast<ASweepSnipePlayerController>(Player))
				{
					Human->Server_SetReady(true);
				}
			}
			Test.Run(0.1f);
			return RunUntil(EDuelPhase::Playing);
		}

		bool RunUntil(EDuelPhase Phase)
		{
			for (float Time = 0.f; Time < 30.f && State->GetDuelPhase() != Phase; Time += 0.1f)
			{
				Test.Run(0.1f);
			}
			return State->GetDuelPhase() == Phase;
		}

		/** Once they're alive. The order of things is that of a real shot: accepted, damage, hit. */
		void Kill(int32 Victim, EWeaponKind Weapon)
		{
			for (float Time = 0.f; Time < 30.f && !IsAlive(Victim); Time += 0.1f)
			{
				Test.Run(0.1f);
			}
			AController* Killer = Players[1 - Victim];
			UVitalsComponent* Vitals = CastChecked<ASweepSnipeCharacter>(Players[Victim]->GetPawn())->GetVitals();
			if (Weapon == EWeaponKind::Rifle)
			{
				const int32 Shot = NextShot++;
				RifleOf(1 - Victim)->OnShotAccepted.Broadcast(Shot);
				Vitals->ApplyHit(EDamageSection::Head, 1.f, Killer, FVector::ZeroVector, FVector::ForwardVector);
				RifleOf(1 - Victim)->OnShotHit.Broadcast(Shot);
			}
			else if (Weapon == EWeaponKind::Melee)
			{
				Vitals->ApplyMelee(0.f, true, Killer, FVector::ZeroVector, FVector::ForwardVector, false);
			}
			else
			{
				Vitals->ApplyBlast(0.f, true, Killer, FVector::ZeroVector, FVector::ForwardVector, Weapon);
			}
		}

		bool IsAlive(int32 Player) const
		{
			const ASweepSnipeCharacter* Character = Cast<ASweepSnipeCharacter>(Players[Player]->GetPawn());
			return Character && !Character->GetVitals()->IsDead();
		}
	};
}

using namespace SweepSnipeResultTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMatchRecordTest, "SweepSnipe.Game.Results.Record", TestFlags)
bool FMatchRecordTest::RunTest(const FString& Parameters)
{
	FMatchRecord Record;
	FGuid::Parse(TEXT("0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c11"), Record.Id);
	Record.Map = TEXT("Drydock");
	Record.Seconds = 312;
	Record.KillsToWin = 2;
	Record.bRated = true;
	Record.Join(0, 0, TEXT("76561198000000001"));
	Record.Join(1, 1, TEXT("76561198000000002"));

	Record.OnShotFired(0, 1);
	Record.OnShotFired(0, 2);
	Record.OnShotFired(0, 3);
	Record.OnShotHit(0, 2);
	Record.OnShotHit(0, 2); // It went through someone and hit another.
	Record.OnShotHit(0, 9); // From before play began.
	Record.OnShotFired(INDEX_NONE, 1);
	Record.OnKill(0, 1, EWeaponKind::Rifle, true);
	Record.OnKill(1, 0, EWeaponKind::Rocket, false);
	Record.OnKill(0, 1, EWeaponKind::Melee, false);
	Record.Winner = 0;
	TestEqual(TEXT("What the match service takes"), Record.ToJson(), FString(Json));
	TestEqual(TEXT("Signed as it expects"), FResultReporter::Sign(Json, SigningKey), FString(Signature));

	Record.OnKill(INDEX_NONE, 1, EWeaponKind::Grenade, false);
	Record.OnKill(1, 1, EWeaponKind::Grenade, false);
	TestTrue(TEXT("Your own doing is only a death"), Record.Players[1].Deaths == 4 && Record.Players[1].Kills == 1 && Record.Players[1].GrenadeKills == 0);
	TestTrue(TEXT("Between two people we know"), Record.HasAccounts());
	Record.Players[1].AccountId.Reset();
	TestFalse(TEXT("Or not"), Record.HasAccounts());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWonMatchTest, "SweepSnipe.Game.Results.Won", TestFlags)
bool FWonMatchTest::RunTest(const FString& Parameters)
{
	FDuel Duel;
	Duel.StateOf(0)->SetReady(true);
	if (!TestTrue(TEXT("Starts"), Duel.Start()))
	{
		return false;
	}
	const int32 KillsToWin = USweepSnipeMatchSettings::Get().DuelKillsToWin;
	Duel.RifleOf(1)->OnShotAccepted.Broadcast(1000);
	Duel.Kill(0, EWeaponKind::Rocket);
	Duel.Kill(1, EWeaponKind::Grenade);
	for (int32 Kills = 1; Kills < KillsToWin; ++Kills)
	{
		Duel.Kill(1, EWeaponKind::Rifle);
	}
	TestTrue(TEXT("Won"), Duel.State->GetDuelPhase() == EDuelPhase::MatchOver);
	Duel.RifleOf(0)->OnShotAccepted.Broadcast(1001);
	TestTrue(TEXT("Not final while the result shows"), Duel.Records.IsEmpty());
	Duel.RunUntil(EDuelPhase::Lobby);
	Duel.Test.Run(5.f);
	if (!TestEqual(TEXT("Recorded once"), Duel.Records.Num(), 1))
	{
		return false;
	}
	const FMatchRecord& Record = Duel.Records[0];
	const FMatchRecord::FPlayer& Winner = Record.Players[0];
	const FMatchRecord::FPlayer& Loser = Record.Players[1];
	TestTrue(TEXT("By score"), Record.EndedBy == EEndedBy::Score && Record.Winner == 0 && Record.KillsToWin == KillsToWin && Record.Id.IsValid());
	TestTrue(TEXT("Took a while"), Record.Seconds > 0);
	TestEqual(TEXT("Accounts"), Winner.AccountId + Loser.AccountId, FString(TEXT("7656119800000000176561198000000002")));
	TestTrue(TEXT("Winner's kills"), Winner.Kills == KillsToWin && Winner.GrenadeKills == 1 && Winner.RifleKills == KillsToWin - 1 && Winner.HeadshotKills == KillsToWin - 1 && Winner.Deaths == 1);
	TestTrue(TEXT("Shots, the winning one included and later ones not"), Winner.ShotsFired == KillsToWin - 1 && Winner.ShotsHit == KillsToWin - 1);
	TestTrue(TEXT("Loser"), Loser.Kills == 1 && Loser.RocketKills == 1 && Loser.Deaths == KillsToWin && Loser.ShotsFired == 1 && Loser.ShotsHit == 0);

	TestTrue(TEXT("Another match"), Duel.Start());
	Duel.Kill(1, EWeaponKind::Melee);
	Duel.Players[1]->Destroy();
	Duel.Test.Run(3.f);
	TestTrue(TEXT("Has a record of its own"), Duel.Records.Num() == 2 && Duel.Records[1].Id != Duel.Records[0].Id && Duel.Records[1].Players[0].Kills == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLeftMatchTest, "SweepSnipe.Game.Results.Leaving", TestFlags)
bool FLeftMatchTest::RunTest(const FString& Parameters)
{
	{
		FDuel Duel;
		Duel.Start();
		Duel.Kill(0, EWeaponKind::Melee);
		Duel.Players[1]->Destroy();
		TestTrue(TEXT("Waits for the other"), Duel.Records.IsEmpty());
		Duel.Test.Run(3.f);
		TestTrue(TEXT("Whoever leaves loses, even if they were ahead"), Duel.Records.Num() == 1 && Duel.Records[0].EndedBy == EEndedBy::Leaving && Duel.Records[0].Winner == 0
			&& Duel.Records[0].Players[1].Kills == 1);
		Duel.Players[0]->Destroy();
		Duel.Test.Run(3.f);
		TestEqual(TEXT("Leaving later changes nothing"), Duel.Records.Num(), 1);
	}
	{
		FDuel Duel;
		Duel.Start();
		Duel.Players[0]->Destroy();
		Duel.Test.Run(0.5f);
		Duel.Players[1]->Destroy();
		Duel.Test.Run(3.f);
		TestTrue(TEXT("Both dropping out doesn't count"), Duel.Records.IsEmpty());
	}
	{
		TArray<FMatchRecord> Records;
		{
			FDuel Duel;
			Duel.GameMode->OnMatchRecorded.AddLambda([&Records](const FMatchRecord& Record) { Records.Add(Record); });
			Duel.Start();
			Duel.Players[0]->Destroy();
		}
		TestEqual(TEXT("Isn't lost with the map"), Records.Num(), 1);
	}
	{
		FDuel Duel;
		Duel.StateOf(0)->SetReady(true);
		Duel.StateOf(1)->SetReady(true);
		Duel.Test.Run(0.1f);
		TestTrue(TEXT("Counting down"), Duel.State->GetDuelPhase() == EDuelPhase::Countdown);
		Duel.Players[0]->Destroy();
		Duel.Test.Run(3.f);
		TestTrue(TEXT("Leaving before play doesn't count"), Duel.Records.IsEmpty());
	}
	{
		FDuel Duel;
		Duel.Start();
		for (int32 Kills = 0; Kills < USweepSnipeMatchSettings::Get().DuelKillsToWin; ++Kills)
		{
			Duel.Kill(1, EWeaponKind::Melee);
		}
		Duel.Players[0]->Destroy();
		TestTrue(TEXT("The winner may leave while the result shows"), Duel.Records.Num() == 1 && Duel.Records[0].EndedBy == EEndedBy::Score && Duel.Records[0].Winner == 0);
		Duel.Test.Run(3.f);
		TestEqual(TEXT("Still once"), Duel.Records.Num(), 1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotMatchTest, "SweepSnipe.Game.Results.Bots", TestFlags)
bool FBotMatchTest::RunTest(const FString& Parameters)
{
	{
		FDuel Duel(true);
		if (!TestTrue(TEXT("Starts"), Duel.Start()))
		{
			return false;
		}
		Duel.Players[1]->Destroy();
		Duel.Test.Run(3.f);
		TestTrue(TEXT("Leaving a bot doesn't count"), Duel.Records.IsEmpty());
	}
	{
		FDuel Duel(true);
		Duel.Start();
		for (int32 Kills = 0; Kills < USweepSnipeMatchSettings::Get().DuelKillsToWin; ++Kills)
		{
			Duel.Kill(0, EWeaponKind::Rifle);
		}
		TestTrue(TEXT("Won"), Duel.State->GetDuelPhase() == EDuelPhase::MatchOver);
		Duel.RunUntil(EDuelPhase::Lobby);
		TestTrue(TEXT("Beating one doesn't either"), Duel.Records.IsEmpty());
	}
	{
		FDuel Duel(true);
		Duel.Start();
		Duel.Join();
		Duel.Test.Run(3.f);
		TestTrue(TEXT("Someone who joins plays along, without a result"), Duel.State->GetDuelPhase() == EDuelPhase::Playing && Duel.State->HasTeammates() && Duel.Records.IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMatchmadeTest, "SweepSnipe.Game.Results.Matchmade", TestFlags)
bool FMatchmadeTest::RunTest(const FString& Parameters)
{
	const FMatchedPlayers Two(TEXT("76561198000000001,76561198000000002"));
	TestTrue(TEXT("For two players"), Two.IsMatchmade() && Two.MayJoin(TEXT("76561198000000001")) && Two.MayJoin(TEXT("76561198000000002")));
	TestTrue(TEXT("And nobody else"), !Two.MayJoin(TEXT("76561198000000003")) && !Two.MayJoin(TEXT("7656119800000000")) && !Two.MayJoin(FString()));
	TestTrue(TEXT("Without accounts, for anyone"), FMatchedPlayers(FMatchedPlayers::Anyone).IsMatchmade() && FMatchedPlayers(FMatchedPlayers::Anyone).MayJoin(FString()));
	TestTrue(TEXT("Not matchmade"), !FMatchedPlayers(FString()).IsMatchmade() && FMatchedPlayers(FString()).MayJoin(FString()));

	{
		FDuel Duel;
		TestTrue(TEXT("A hosted match has a host"), !Duel.State->IsMatchmade() && Duel.StateOf(0)->IsHost());
		Duel.Start();
		Duel.Players[1]->Destroy();
		Duel.Test.Run(3.f);
		TestTrue(TEXT("And isn't rated"), Duel.Records.Num() == 1 && !Duel.Records[0].bRated);
	}

	FPlatformMisc::SetEnvironmentVar(FMatchedPlayers::Variable, TEXT("76561198000000001,76561198000000002"));
	ON_SCOPE_EXIT { FPlatformMisc::SetEnvironmentVar(FMatchedPlayers::Variable, TEXT("")); };
	FDuel Duel;
	TestTrue(TEXT("A matchmade one has none"), Duel.State->IsMatchmade() && !Duel.StateOf(0)->IsHost() && !Duel.StateOf(1)->IsHost());
	FString Error;
	Duel.GameMode->PreLogin(FString(), TEXT("1.2.3.4"), FUniqueNetIdRepl(), Error);
	TestTrue(TEXT("Refuses strangers"), Error.Contains(TEXT("two other players")));
	Duel.Start();
	Duel.Players[1]->Destroy();
	Duel.Test.Run(3.f);
	TestTrue(TEXT("Rated"), Duel.Records.Num() == 1 && Duel.Records[0].bRated);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShownRatingTest, "SweepSnipe.Game.Results.ShownRating", TestFlags)
bool FShownRatingTest::RunTest(const FString& Parameters)
{
	FDuel Duel;
	TestFalse(TEXT("None at first"), Duel.StateOf(0)->GetRating().IsSet());
	Duel.GameMode->SetRating(Duel.StateOf(1)->GetAccountId(), 1234);
	TestTrue(TEXT("Only theirs"), Duel.StateOf(1)->GetRating() == 1234 && !Duel.StateOf(0)->GetRating().IsSet());
	Duel.StateOf(0)->SetAccountId(FString());
	Duel.GameMode->SetRating(FString(), 1500);
	TestFalse(TEXT("None without an account"), Duel.StateOf(0)->GetRating().IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRatingChangeTest, "SweepSnipe.Game.Results.RatingChange", TestFlags)
bool FRatingChangeTest::RunTest(const FString& Parameters)
{
	FDuel Duel;
	auto Know = [&Duel](int32 First, int32 Second)
	{
		Duel.GameMode->SetRating(Duel.StateOf(0)->GetAccountId(), First);
		Duel.GameMode->SetRating(Duel.StateOf(1)->GetAccountId(), Second);
	};
	auto Changes = [&Duel](int32 First, int32 Second) { return Duel.StateOf(0)->GetRatingChange() == First && Duel.StateOf(1)->GetRatingChange() == Second; };
	auto Win = [&Duel]()
	{
		for (int32 Kills = 0; Kills < USweepSnipeMatchSettings::Get().DuelKillsToWin; ++Kills)
		{
			Duel.Kill(1, EWeaponKind::Melee);
		}
		return Duel.RunUntil(EDuelPhase::Lobby);
	};
	Know(1200, 1300);
	TestTrue(TEXT("The first rating isn't a change"), Changes(0, 0));
	if (!TestTrue(TEXT("A match"), Duel.Start() && Win()))
	{
		return false;
	}
	Know(1226, 1274);
	TestTrue(TEXT("What it did"), Changes(26, -26));
	Know(1226, 1274);
	TestTrue(TEXT("Stays when they're asked for again"), Changes(26, -26));
	TestTrue(TEXT("Another match"), Duel.Start() && Win());
	TestTrue(TEXT("Isn't taken for the one before"), Changes(0, 0));
	Know(1243, 1257);
	TestTrue(TEXT("What that did"), Changes(17, -17));
	Duel.Players[1]->Destroy();
	Duel.Test.Run(1.f);
	TestEqual(TEXT("Stays when the other leaves the lobby"), Duel.StateOf(0)->GetRatingChange(), 17);
	return true;
}

#if WITH_EDITOR

namespace SweepSnipeResultTests
{
	/** Sends two results to a stand-in for the match service, which gives these answers in turn. */
	struct FSending
	{
		TArray<int32> Answers;
		TArray<FString> Bodies;
		TArray<FString> Signatures;
		TSharedPtr<IHttpRouter> Router;
		FHttpRouteHandle Route;
		TUniquePtr<FResultReporter> Reporter;
		double Deadline = FPlatformTime::Seconds() + 20.0;

		FSending(TArray<int32> InAnswers, double GiveUpSeconds) : Answers(MoveTemp(InAnswers))
		{
			constexpr uint32 Port = 18094;
			Router = FHttpServerModule::Get().GetHttpRouter(Port, true);
			Route = Router->BindRoute(FHttpPath(TEXT("/matches/AAAA-2222/results")), EHttpServerRequestVerbs::VERB_POST,
				FHttpRequestHandler::CreateLambda([this](const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
			{
				const FUTF8ToTCHAR Body(reinterpret_cast<const ANSICHAR*>(Request.Body.GetData()), Request.Body.Num());
				Bodies.Add(FString::ConstructFromPtrSize(Body.Get(), Body.Length()));
				for (const TPair<FString, TArray<FString>>& Header : Request.Headers)
				{
					if (Header.Key.Equals(TEXT("X-SweepSnipe-Signature"), ESearchCase::IgnoreCase) && !Header.Value.IsEmpty())
					{
						Signatures.Add(Header.Value[0]);
					}
				}
				TUniquePtr<FHttpServerResponse> Response = FHttpServerResponse::Create(FString(TEXT("{}")), TEXT("application/json"));
				Response->Code = EHttpServerResponseCodes(Answers[FMath::Min(Bodies.Num(), Answers.Num()) - 1]);
				OnComplete(MoveTemp(Response));
				return true;
			}));
			FHttpServerModule::Get().StartAllListeners();
			Reporter = MakeUnique<FResultReporter>(FResultReporter::FParams{ TEXT("http://127.0.0.1:18094/"), TEXT("AAAA-2222"), SigningKey, 0.2, GiveUpSeconds });
			Reporter->Add(Json);
			Reporter->Add(TEXT("{}"));
		}

		~FSending()
		{
			Reporter.Reset();
			Router->UnbindRoute(Route);
		}
	};

	/** Expects this many requests before the reporter is done, the last of them with the second result if bSecond. */
	void ExpectSent(FAutomationTestBase* Test, TArray<int32> Answers, double GiveUpSeconds, int32 AtLeast, int32 AtMost, bool bSecond)
	{
		const TSharedPtr<TUniquePtr<FSending>> Holder = MakeShared<TUniquePtr<FSending>>();
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Test, Holder, Answers, GiveUpSeconds, AtLeast, AtMost, bSecond]()
		{
			if (!*Holder)
			{
				*Holder = MakeUnique<FSending>(Answers, GiveUpSeconds);
			}
			FSending& Sending = **Holder;
			if (Sending.Reporter->IsBusy() && FPlatformTime::Seconds() < Sending.Deadline)
			{
				return false;
			}
			Test->TestFalse(TEXT("Done"), Sending.Reporter->IsBusy());
			Test->TestTrue(FString::Printf(TEXT("Requests: %d"), Sending.Bodies.Num()), Sending.Bodies.Num() >= AtLeast && Sending.Bodies.Num() <= AtMost);
			Test->TestTrue(TEXT("The first, signed"), !Sending.Bodies.IsEmpty() && Sending.Bodies[0] == Json && Sending.Signatures.Num() == Sending.Bodies.Num() && Sending.Signatures[0] == Signature);
			Test->TestEqual(TEXT("The second"), !Sending.Bodies.IsEmpty() && Sending.Bodies.Last() == TEXT("{}"), bSecond);
			Holder->Reset();
			return true;
		}));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FResultReporterTest, "SweepSnipe.Game.Results.Sending", TestFlags)
bool FResultReporterTest::RunTest(const FString& Parameters)
{
	ExpectSent(this, { 204 }, 10.0, 2, 2, true);
	ExpectSent(this, { 503, 429, 204 }, 10.0, 4, 4, true); // Tries again.
	ExpectSent(this, { 400, 204 }, 10.0, 2, 2, true); // Doesn't.
	ExpectSent(this, { 503 }, 1.0, 2, 8, false); // Not forever.

	FResultReporter Nowhere(FResultReporter::FParams{ FString(), TEXT("AAAA-2222"), SigningKey });
	Nowhere.Add(Json);
	TestFalse(TEXT("Without a service there's nothing to do"), Nowhere.IsBusy());
	return true;
}

namespace SweepSnipeResultTests
{
	/** Sends a replay to a stand-in for the match service and the storage. Each gives its answers in turn. */
	struct FUploading
	{
		/** To asking for a link, sending the file and saying that it's there. */
		TArray<int32> Answers[3];
		int32 Asked[3] = {};
		TArray<uint8> Sent;
		bool bSigned = true;
		bool bAsBlob = true;
		bool bReady = false;
		TSharedPtr<IHttpRouter> Router;
		TArray<FHttpRouteHandle> Routes;
		FString File = FPaths::ConvertRelativePathToFull(FPaths::AutomationTransientDir() / TEXT("Upload.replay"));
		TUniquePtr<FReplayUploader> Uploader;
		double Deadline = FPlatformTime::Seconds() + 20.0;

		FUploading(TArray<int32> Links, TArray<int32> Files, TArray<int32> Dones, double GiveUpSeconds) : Answers{ MoveTemp(Links), MoveTemp(Files), MoveTemp(Dones) }
		{
			Router = FHttpServerModule::Get().GetHttpRouter(18094, true);
			Bind(0, TEXT("/matches/AAAA-2222/replays"), EHttpServerRequestVerbs::VERB_POST);
			Bind(1, TEXT("/storage"), EHttpServerRequestVerbs::VERB_PUT);
			Bind(2, TEXT("/matches/AAAA-2222/replays/done"), EHttpServerRequestVerbs::VERB_POST);
			FHttpServerModule::Get().StartAllListeners();
			FFileHelper::SaveArrayToFile(TArray<uint8>{ 1, 0, 255, 7 }, *File);
			Uploader = MakeUnique<FReplayUploader>(FResultReporter::FParams{ TEXT("http://127.0.0.1:18094/"), TEXT("AAAA-2222"), SigningKey, 0.2, GiveUpSeconds });
			Uploader->IsReady = [this](const FString&) { return bReady; };
			Uploader->Add(FGuid(TEXT("0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c11")), File);
		}

		~FUploading()
		{
			Uploader.Reset();
			for (const FHttpRouteHandle& Route : Routes)
			{
				Router->UnbindRoute(Route);
			}
			IFileManager::Get().Delete(*File, false, false, true);
		}

		void Bind(int32 Step, const TCHAR* Path, EHttpServerRequestVerbs Verb)
		{
			Routes.Add(Router->BindRoute(FHttpPath(Path), Verb, FHttpRequestHandler::CreateLambda([this, Step](const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
			{
				const auto Has = [&Request](const TCHAR* Name, const FString& Value)
				{
					return Request.Headers.Array().ContainsByPredicate([&](const TPair<FString, TArray<FString>>& Header) { return Header.Key.Equals(Name, ESearchCase::IgnoreCase) && Header.Value.Contains(Value); });
				};
				if (Step == 1)
				{
					Sent = Request.Body;
					bAsBlob &= Has(TEXT("x-ms-blob-type"), TEXT("BlockBlob")) && Request.QueryParams.Array().Contains(TPair<FString, FString>(TEXT("sig"), TEXT("a+b")));
				}
				else
				{
					const FUTF8ToTCHAR Body(reinterpret_cast<const ANSICHAR*>(Request.Body.GetData()), Request.Body.Num());
					// The service's tests read the same (ReplayTests.cs).
					const FString Expected = TEXT("{\"match\":\"0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c11\",\"version\":") + FString::FromInt(Replay::Version) + TEXT("}");
					bSigned &= FString::ConstructFromPtrSize(Body.Get(), Body.Length()) == Expected && Has(TEXT("X-SweepSnipe-Signature"), FResultReporter::Sign(Expected, SigningKey));
				}
				TUniquePtr<FHttpServerResponse> Response = FHttpServerResponse::Create(FString(TEXT("{\"url\":\"http://127.0.0.1:18094/storage?sig=a%2Bb\"}")), TEXT("application/json"));
				Response->Code = EHttpServerResponseCodes(Answers[Step][FMath::Min(Asked[Step]++, Answers[Step].Num() - 1)]);
				OnComplete(MoveTemp(Response));
				return true;
			})));
		}
	};

	/** Expects this many requests of each kind, or at least that many if it never succeeds. */
	void ExpectUpload(FAutomationTestBase* Test, const FString& What, TArray<int32> Links, TArray<int32> Files, TArray<int32> Dones, double GiveUpSeconds, TArray<int32> Asked, bool bAtLeast = false)
	{
		const TSharedPtr<TUniquePtr<FUploading>> Holder = MakeShared<TUniquePtr<FUploading>>();
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Holder, Links, Files, Dones, GiveUpSeconds]()
		{
			*Holder = MakeUnique<FUploading>(Links, Files, Dones, GiveUpSeconds);
			return true;
		}));
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Test, Holder, What]()
		{
			Test->TestTrue(What + TEXT(": waits until it's ready"), (*Holder)->Uploader->IsBusy() && (*Holder)->Asked[0] == 0);
			(*Holder)->bReady = true;
		}, 0.3f));
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Test, Holder, What, Asked, bAtLeast]()
		{
			FUploading& Uploading = **Holder;
			if (Uploading.Uploader->IsBusy() && FPlatformTime::Seconds() < Uploading.Deadline)
			{
				return false;
			}
			Test->TestFalse(What + TEXT(": done"), Uploading.Uploader->IsBusy());
			for (int32 Step = 0; Step < 3; ++Step)
			{
				Test->TestTrue(FString::Printf(TEXT("%s: requests %d: %d"), *What, Step, Uploading.Asked[Step]), Uploading.Asked[Step] == Asked[Step] || (bAtLeast && Uploading.Asked[Step] > Asked[Step]));
			}
			Test->TestTrue(What + TEXT(": signed, and sent as the storage wants it"), Uploading.bSigned && Uploading.bAsBlob);
			Test->TestTrue(What + TEXT(": the whole file"), Asked[1] == 0 || Uploading.Sent == TArray<uint8>{ 1, 0, 255, 7 });
			Test->TestFalse(What + TEXT(": deletes it here"), FPaths::FileExists(Uploading.File));
			Holder->Reset();
			return true;
		}));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReplayUploaderTest, "SweepSnipe.Replay.Uploading", TestFlags)
bool FReplayUploaderTest::RunTest(const FString& Parameters)
{
	ExpectUpload(this, TEXT("Sent"), { 200 }, { 201 }, { 204 }, 10.0, { 1, 1, 1 });
	ExpectUpload(this, TEXT("Tries again"), { 503, 200 }, { 403, 201 }, { 503, 204 }, 10.0, { 4, 3, 2 });
	ExpectUpload(this, TEXT("Refused"), { 404 }, { 201 }, { 204 }, 10.0, { 1, 0, 0 });
	ExpectUpload(this, TEXT("Refused in the end"), { 200 }, { 201 }, { 413 }, 10.0, { 1, 1, 1 });
	ExpectUpload(this, TEXT("Not forever"), { 200 }, { 500 }, { 204 }, 1.0, { 2, 2, 0 }, true);

	FReplayUploader Nowhere(FResultReporter::FParams{ FString(), TEXT("AAAA-2222"), SigningKey });
	Nowhere.Add(FGuid::NewGuid(), TEXT("Nothing.replay"));
	TestFalse(TEXT("Without a service there's nothing to do"), Nowhere.IsBusy() || Nowhere.IsEnabled());

	FReplayUploader Waiting(FResultReporter::FParams{ TEXT("http://127.0.0.1:18094/"), TEXT("AAAA-2222"), SigningKey, 0.2, 0.0 });
	Waiting.IsReady = [](const FString&) { return false; };
	Waiting.Add(FGuid::NewGuid(), TEXT("Nothing.replay"));
	FTSTicker::GetCoreTicker().Tick(0.2f);
	TestFalse(TEXT("One that never gets ready doesn't keep the server up"), Waiting.IsBusy());
	return true;
}

namespace SweepSnipeResultTests
{
	/** Asks a stand-in for the match service, which gives these answers in turn, for ratings. */
	struct FAsking
	{
		TArray<TPair<int32, FString>> Answers;
		TArray<FString> Bodies;
		TArray<int32> Ratings;
		bool bSigned = true;
		TSharedPtr<IHttpRouter> Router;
		FHttpRouteHandle Route;
		TUniquePtr<FRatingReader> Reader;
		double Deadline = FPlatformTime::Seconds() + 20.0;

		FAsking(TArray<TPair<int32, FString>> InAnswers, double GiveUpSeconds) : Answers(MoveTemp(InAnswers))
		{
			Router = FHttpServerModule::Get().GetHttpRouter(18094, true);
			Route = Router->BindRoute(FHttpPath(TEXT("/matches/AAAA-2222/ratings")), EHttpServerRequestVerbs::VERB_POST,
				FHttpRequestHandler::CreateLambda([this](const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
			{
				const FUTF8ToTCHAR Body(reinterpret_cast<const ANSICHAR*>(Request.Body.GetData()), Request.Body.Num());
				Bodies.Add(FString::ConstructFromPtrSize(Body.Get(), Body.Length()));
				bSigned &= Request.Headers.Array().ContainsByPredicate([this](const TPair<FString, TArray<FString>>& Header)
				{
					return Header.Key.Equals(TEXT("X-SweepSnipe-Signature"), ESearchCase::IgnoreCase) && Header.Value.Contains(FResultReporter::Sign(Bodies.Last(), SigningKey));
				});
				const TPair<int32, FString>& Answer = Answers[FMath::Min(Bodies.Num(), Answers.Num()) - 1];
				TUniquePtr<FHttpServerResponse> Response = FHttpServerResponse::Create(Answer.Value, TEXT("application/json"));
				Response->Code = EHttpServerResponseCodes(Answer.Key);
				OnComplete(MoveTemp(Response));
				return true;
			}));
			FHttpServerModule::Get().StartAllListeners();
			Reader = MakeUnique<FRatingReader>(FResultReporter::FParams{ TEXT("http://127.0.0.1:18094/"), TEXT("AAAA-2222"), SigningKey, 0.2, GiveUpSeconds });
			Reader->OnRating = [this](const FString&, int32 Rating) { Ratings.Add(Rating); };
			Reader->Ask(TEXT("76561198000000001"));
			Reader->Ask(TEXT("76561198000000001")); // Once is enough.
		}

		~FAsking()
		{
			Reader.Reset();
			Router->UnbindRoute(Route);
		}
	};

	void ExpectRating(FAutomationTestBase* Test, TArray<TPair<int32, FString>> Answers, double GiveUpSeconds, TOptional<int32> Rating, int32 AtLeast, int32 AtMost)
	{
		const TSharedPtr<TUniquePtr<FAsking>> Holder = MakeShared<TUniquePtr<FAsking>>();
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Test, Holder, Answers, GiveUpSeconds, Rating, AtLeast, AtMost]()
		{
			if (!*Holder)
			{
				*Holder = MakeUnique<FAsking>(Answers, GiveUpSeconds);
			}
			FAsking& Asking = **Holder;
			if (Asking.Reader->IsBusy() && FPlatformTime::Seconds() < Asking.Deadline)
			{
				return false;
			}
			Test->TestFalse(TEXT("Done"), Asking.Reader->IsBusy());
			Test->TestTrue(FString::Printf(TEXT("Requests: %d"), Asking.Bodies.Num()), Asking.Bodies.Num() >= AtLeast && Asking.Bodies.Num() <= AtMost);
			Test->TestTrue(TEXT("Asks for the account, signed"), !Asking.Bodies.IsEmpty() && Asking.Bodies[0] == TEXT("{\"account\":\"76561198000000001\"}") && Asking.bSigned);
			Test->TestTrue(TEXT("The answer"), Rating ? Asking.Ratings == TArray<int32>{ *Rating } : Asking.Ratings.IsEmpty());
			if (Rating)
			{
				Asking.Reader->Ask(TEXT("76561198000000001"));
				Test->TestTrue(TEXT("Remembers it"), Asking.Ratings.Num() == 2 && !Asking.Reader->IsBusy());
				Asking.Reader->Forget();
				Asking.Reader->Ask(TEXT("76561198000000001"));
				Test->TestTrue(TEXT("Until told to forget"), Asking.Ratings.Num() == 2 && Asking.Reader->IsBusy());
			}
			Holder->Reset();
			return true;
		}));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRatingReaderTest, "SweepSnipe.Game.Results.Ratings", TestFlags)
bool FRatingReaderTest::RunTest(const FString& Parameters)
{
	const TPair<int32, FString> Good(200, TEXT("{\"rating\":1234}"));
	const TPair<int32, FString> Waking(503, TEXT("{}"));
	ExpectRating(this, { Good }, 10.0, 1234, 1, 1);
	ExpectRating(this, { Waking, Waking, Good }, 10.0, 1234, 3, 3); // Tries again.
	ExpectRating(this, { { 404, TEXT("") } }, 10.0, {}, 1, 1); // Doesn't: there's no database.
	ExpectRating(this, { { 200, TEXT("{}") } }, 10.0, {}, 1, 1);
	ExpectRating(this, { Waking }, 1.0, {}, 2, 8); // Not forever.
	return true;
}

#endif

#endif // WITH_DEV_AUTOMATION_TESTS

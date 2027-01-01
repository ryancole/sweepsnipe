// Copyright Epic Games, Inc. All Rights Reserved.

// Only the editor has the HTTP server.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "HttpPath.h"
#include "HttpServerModule.h"
#include "HttpServerRequest.h"
#include "HttpServerResponse.h"
#include "IHttpRouter.h"
#include "Misc/AutomationTest.h"
#include "Online/MatchSearch.h"
#include "Online/MatchService.h"
#include "Online/StatsService.h"
#include "Settings/SweepSnipeSettings.h"
#include "UI/LeaderboardTable.h"
#include "UI/PlayerRank.h"
#include "UI/SGlobe.h"
#include "UI/SRatingChange.h"
#include "UI/StatsTable.h"

namespace SweepSnipeMatchServiceTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr uint32 Port = 18093;
	constexpr double TimeoutSeconds = 30.0;

	struct FAnswer
	{
		int32 Status;
		const TCHAR* Json;
	};

	/** Hosts a match, or joins one, with a stand-in for the match service, which gives these answers in turn. */
	struct FRun
	{
		TArray<FAnswer> Answers;
		int32 Asked = 0;
		int32 Deleted = 0;
		TSharedPtr<IHttpRouter> Router;
		TArray<FHttpRouteHandle> Routes;
		FString OldUrl;
		FMatchService Service;
		bool bDone = false;
		FText Error;
		FMatchInfo Match;
		double Deadline = 0.0;

		explicit FRun(TArray<FAnswer> InAnswers, bool bJoin = false, bool bPass = false) : Answers(MoveTemp(InAnswers))
		{
			Router = FHttpServerModule::Get().GetHttpRouter(Port, true);
			auto Handler = FHttpRequestHandler::CreateLambda([this](const FHttpServerRequest&, const FHttpResultCallback& OnComplete)
			{
				const FAnswer& Answer = Answers[FMath::Min(Asked++, Answers.Num() - 1)];
				TUniquePtr<FHttpServerResponse> Response = FHttpServerResponse::Create(FString(Answer.Json), TEXT("application/json"));
				Response->Code = EHttpServerResponseCodes(Answer.Status);
				OnComplete(MoveTemp(Response));
				return true;
			});
			if (Router)
			{
				Routes.Add(Router->BindRoute(FHttpPath(TEXT("/matches")), EHttpServerRequestVerbs::VERB_POST, Handler));
				Routes.Add(Router->BindRoute(FHttpPath(TEXT("/matches/7K3M-Q2XP")), EHttpServerRequestVerbs::VERB_GET, Handler));
				Routes.Add(Router->BindRoute(FHttpPath(TEXT("/matches/7K3M-Q2XP/pass")), EHttpServerRequestVerbs::VERB_POST, Handler));
				Routes.Add(Router->BindRoute(FHttpPath(TEXT("/matches/7K3M-Q2XP")), EHttpServerRequestVerbs::VERB_DELETE,
					FHttpRequestHandler::CreateLambda([this](const FHttpServerRequest&, const FHttpResultCallback& OnComplete)
				{
					++Deleted;
					OnComplete(FHttpServerResponse::Create(FString(), TEXT("application/json")));
					return true;
				})));
				FHttpServerModule::Get().StartAllListeners();
			}
			OldUrl = USweepSnipeSettings::Get().EditorMatchServiceUrl;
			GetMutableDefault<USweepSnipeSettings>()->EditorMatchServiceUrl = FString::Printf(TEXT("http://127.0.0.1:%u"), Port);
			Deadline = FPlatformTime::Seconds() + TimeoutSeconds;
			auto OnDone = [this](const FText& InError, const FMatchInfo& InMatch)
			{
				bDone = true;
				Error = InError;
				Match = InMatch;
			};
			if (bPass)
			{
				Service.GetPass({ TEXT("7K3M-Q2XP"), TEXT("20.1.2.3:7777") }, OnDone);
			}
			else if (bJoin)
			{
				Service.Find(TEXT("7K3M-Q2XP"), OnDone);
			}
			else
			{
				Service.Create(FSoftObjectPath(TEXT("/Game/Maps/Drydock.Drydock")), OnDone);
			}
		}

		~FRun()
		{
			Service.Cancel();
			GetMutableDefault<USweepSnipeSettings>()->EditorMatchServiceUrl = OldUrl;
			for (const FHttpRouteHandle& Route : Routes)
			{
				Router->UnbindRoute(Route);
			}
		}
	};

	constexpr const TCHAR* Starting = TEXT("{\"code\":\"7K3M-Q2XP\",\"status\":\"starting\"}");
	constexpr const TCHAR* Ready = TEXT("{\"code\":\"7K3M-Q2XP\",\"status\":\"ready\",\"address\":\"20.1.2.3:7777\"}");
	constexpr const TCHAR* TrafficKey = TEXT("A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1");
	constexpr const TCHAR* Failed = TEXT("{\"code\":\"7K3M-Q2XP\",\"status\":\"failed\"}");
}

using namespace SweepSnipeMatchServiceTests;

DEFINE_LATENT_AUTOMATION_COMMAND_FOUR_PARAMETER(FWaitForMatch, FAutomationTestBase*, Test, TSharedPtr<FRun>, Run, FString, Address, int32, Asked);
bool FWaitForMatch::Update()
{
	if (!Run->bDone && FPlatformTime::Seconds() < Run->Deadline)
	{
		return false;
	}
	Test->TestTrue(TEXT("Answers"), Run->bDone);
	Test->TestFalse(TEXT("Isn't busy afterwards"), Run->Service.IsBusy());
	Test->TestEqual(TEXT("Address"), Run->Match.Address, Address);
	Test->TestEqual(TEXT("Has an error only without a match"), Run->Error.IsEmpty(), !Address.IsEmpty());
	Test->TestEqual(TEXT("Times asked"), Run->Asked, Asked);
	Run.Reset();
	return true;
}

/** Expects this address, or an error if it's empty, after asking the service this many times. */
#define SWEEPSNIPE_MATCH_SERVICE_TEST(Class, Name, Address, Asked, ...) \
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "SweepSnipe.Game.MatchService." Name, TestFlags) \
	bool Class::RunTest(const FString& Parameters) \
	{ \
		ADD_LATENT_AUTOMATION_COMMAND(FWaitForMatch(this, MakeShared<FRun>(TArray<FAnswer>{ __VA_ARGS__ }), FString(Address), Asked)); \
		return true; \
	}

SWEEPSNIPE_MATCH_SERVICE_TEST(FMatchServiceReadyTest, "ReadyAtOnce", TEXT("20.1.2.3:7777"), 1, { 201, Ready })
SWEEPSNIPE_MATCH_SERVICE_TEST(FMatchServiceWaitTest, "WaitsForTheServer", TEXT("20.1.2.3:7777"), 4, { 202, Starting }, { 200, Starting }, { 500, TEXT("{}") }, { 200, Ready })
SWEEPSNIPE_MATCH_SERVICE_TEST(FMatchServiceFailedTest, "ServerFails", TEXT(""), 2, { 202, Starting }, { 200, Failed })
SWEEPSNIPE_MATCH_SERVICE_TEST(FMatchServiceGoneTest, "ServerGoes", TEXT(""), 2, { 202, Starting }, { 404, TEXT("{}") })
SWEEPSNIPE_MATCH_SERVICE_TEST(FMatchServiceRefusedTest, "Refused", TEXT(""), 1, { 401, TEXT("{}") })

/** Expects to join with this pass, or not at all. */
static void ExpectPass(FAutomationTestBase* Test, const FAnswer& Answer, bool bJoins, const FString& Pass)
{
	const TSharedPtr<FRun> Run = MakeShared<FRun>(TArray<FAnswer>{ Answer }, false, true);
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Test, Run, bJoins, Pass]()
	{
		if (!Run->bDone && FPlatformTime::Seconds() < Run->Deadline)
		{
			return false;
		}
		Test->TestTrue(TEXT("Answers"), Run->bDone);
		Test->TestEqual(TEXT("Has an error only if it can't join"), Run->Error.IsEmpty(), bJoins);
		Test->TestEqual(TEXT("Keeps the address"), Run->Match.Address, FString(bJoins ? TEXT("20.1.2.3:7777") : TEXT("")));
		Test->TestEqual(TEXT("Keeps the code"), Run->Match.Code, FString(bJoins ? TEXT("7K3M-Q2XP") : TEXT("")));
		Test->TestEqual(TEXT("Pass"), Run->Match.Pass, Pass);
		Test->TestEqual(TEXT("A key with every pass"), Run->Match.TrafficKey, FString(Pass.IsEmpty() ? TEXT("") : TrafficKey));
		Test->TestEqual(TEXT("Times asked"), Run->Asked, 1);
		return true;
	}));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMatchServicePassTest, "SweepSnipe.Game.MatchService.GetsAPass", TestFlags)
bool FMatchServicePassTest::RunTest(const FString& Parameters)
{
	ExpectPass(this, { 200, TEXT("{\"pass\":\"76561198000000001-A5\",\"key\":\"A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1\"}") }, true, TEXT("76561198000000001-A5"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMatchServiceNoPassTest, "SweepSnipe.Game.MatchService.NeedsNoPass", TestFlags)
bool FMatchServiceNoPassTest::RunTest(const FString& Parameters)
{
	ExpectPass(this, { 204, TEXT("") }, true, FString());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMatchServiceDeniedTest, "SweepSnipe.Game.MatchService.PassRefused", TestFlags)
bool FMatchServiceDeniedTest::RunTest(const FString& Parameters)
{
	ExpectPass(this, { 401, TEXT("{}") }, false, FString());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMatchServiceBadPassTest, "SweepSnipe.Game.MatchService.PassMakesNoSense", TestFlags)
bool FMatchServiceBadPassTest::RunTest(const FString& Parameters)
{
	ExpectPass(this, { 200, TEXT("{}") }, false, FString());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMatchServiceParsePassTest, "SweepSnipe.Game.MatchService.ParsePass", TestFlags)
bool FMatchServiceParsePassTest::RunTest(const FString& Parameters)
{
	auto Parsed = [](const FString& Pass, const FString& Key)
	{
		FMatchInfo Match;
		return FMatchService::ParsePass(FString::Printf(TEXT("{\"pass\":\"%s\",\"key\":\"%s\"}"), *Pass, *Key), Match) ? Match.Pass + TEXT(" ") + Match.TrafficKey : FString();
	};
	FMatchInfo Ignored;
	TestEqual(TEXT("A pass and its key"), Parsed(TEXT("1-A5"), TrafficKey), FString::Printf(TEXT("1-A5 %s"), TrafficKey));
	TestEqual(TEXT("Can't add options to the URL"), Parsed(TEXT("1-A5?Name=x"), TrafficKey), FString());
	TestEqual(TEXT("Nobody's"), Parsed(TEXT("A5"), TrafficKey), FString());
	TestEqual(TEXT("Too short a key"), Parsed(TEXT("1-A5"), TEXT("A1")), FString());
	TestEqual(TEXT("Not a key"), Parsed(TEXT("1-A5"), FString(TrafficKey).LeftChop(1) + TEXT("G")), FString());
	TestFalse(TEXT("A pass without a key"), FMatchService::ParsePass(TEXT("{\"pass\":\"1-A5\"}"), Ignored));
	TestFalse(TEXT("Not JSON"), FMatchService::ParsePass(TEXT("oops"), Ignored));
	TestEqual(TEXT("Whose pass it is"), FMatchService::GetPassOwner(TEXT("76561198000000001-A5")), FString(TEXT("76561198000000001")));

	// Without a join code there's nobody to ask.
	FMatchService Service;
	FString Address;
	Service.GetPass({ FString(), TEXT("20.1.2.3:7777") }, [&Address](const FText&, const FMatchInfo& Match) { Address = Match.Address; });
	TestEqual(TEXT("Joins by address at once"), Address, FString(TEXT("20.1.2.3:7777")));
	return true;
}

/** Cancels once the server is starting. Only whoever hosts may end the match with that. */
static void CancelWhileStarting(FAutomationTestBase* Test, bool bJoin)
{
	const TSharedPtr<FRun> Run = MakeShared<FRun>(TArray<FAnswer>{ { 202, Starting } }, bJoin);
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Test, Run]()
	{
		if (Run->Asked < 2 && FPlatformTime::Seconds() < Run->Deadline)
		{
			return false;
		}
		Run->Service.Cancel();
		Test->TestFalse(TEXT("Isn't busy"), Run->Service.IsBusy());
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Test, Run, bJoin]()
	{
		Test->TestFalse(TEXT("Never answers"), Run->bDone);
		Test->TestEqual(TEXT("Doesn't ask again"), Run->Asked, 2);
		Test->TestEqual(TEXT("Deletes the match"), Run->Deleted, bJoin ? 0 : 1);
	}, 3.f));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMatchServiceCancelHostTest, "SweepSnipe.Game.MatchService.CancelHosting", TestFlags)
bool FMatchServiceCancelHostTest::RunTest(const FString& Parameters)
{
	CancelWhileStarting(this, false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMatchServiceCancelJoinTest, "SweepSnipe.Game.MatchService.CancelJoining", TestFlags)
bool FMatchServiceCancelJoinTest::RunTest(const FString& Parameters)
{
	CancelWhileStarting(this, true);
	return true;
}

namespace SweepSnipeMatchServiceTests
{
	/** As the match service answers, with each stat different (StatsTests.cs has the same names). */
	constexpr const TCHAR* StatsJson = TEXT("{\"matches\":8,\"wins\":6,\"seconds\":4980,\"kills\":36,\"deaths\":24,\"rifleKills\":20,\"headshotKills\":15,\"grenadeKills\":7,\"rocketKills\":5,\"meleeKills\":4,\"shotsFired\":1200,\"shotsHit\":300,\"rating\":1234}");

	/** As the match service answers someone in second place (StatsTests.cs has the same). */
	constexpr const TCHAR* LeaderboardJson = TEXT("{\"players\":2,\"place\":2,\"rating\":1180,\"top\":[{\"place\":1,\"name\":\"Ann\",\"rating\":1220,\"you\":false},{\"place\":2,\"rating\":1180,\"you\":true}]}");

	/** Asks a stand-in for the match service, which gives these answers in turn, for stats. */
	struct FStatsRun
	{
		TArray<FAnswer> Answers;
		int32 Asked = 0;
		TSharedPtr<IHttpRouter> Router;
		FHttpRouteHandle Route;
		FString OldUrl;
		FStatsService Service;
		bool bDone = false;
		FText Error;
		FPlayerStats Stats;
		double Deadline = FPlatformTime::Seconds() + TimeoutSeconds;

		explicit FStatsRun(TArray<FAnswer> InAnswers) : Answers(MoveTemp(InAnswers))
		{
			Router = FHttpServerModule::Get().GetHttpRouter(Port, true);
			Route = Router->BindRoute(FHttpPath(TEXT("/stats")), EHttpServerRequestVerbs::VERB_GET, FHttpRequestHandler::CreateLambda([this](const FHttpServerRequest&, const FHttpResultCallback& OnComplete)
			{
				const FAnswer& Answer = Answers[FMath::Min(Asked++, Answers.Num() - 1)];
				TUniquePtr<FHttpServerResponse> Response = FHttpServerResponse::Create(FString(Answer.Json), TEXT("application/json"));
				Response->Code = EHttpServerResponseCodes(Answer.Status);
				OnComplete(MoveTemp(Response));
				return true;
			}));
			FHttpServerModule::Get().StartAllListeners();
			OldUrl = USweepSnipeSettings::Get().EditorMatchServiceUrl;
			GetMutableDefault<USweepSnipeSettings>()->EditorMatchServiceUrl = FString::Printf(TEXT("http://127.0.0.1:%u"), Port);
			Service.RetrySeconds = 0.2;
			Service.GiveUpSeconds = 2.0;
			Service.Get([this](const FText& InError, const FPlayerStats& InStats)
			{
				bDone = true;
				Error = InError;
				Stats = InStats;
			});
		}

		~FStatsRun()
		{
			Service.Cancel();
			GetMutableDefault<USweepSnipeSettings>()->EditorMatchServiceUrl = OldUrl;
			Router->UnbindRoute(Route);
		}
	};

	/** Expects stats, or an error, after asking at least this many times, and no more unless bMore. */
	void ExpectStats(FAutomationTestBase* Test, TArray<FAnswer> Answers, bool bStats, int32 Asked, bool bMore = false)
	{
		const TSharedRef<TUniquePtr<FStatsRun>> Holder = MakeShared<TUniquePtr<FStatsRun>>();
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Test, Holder, Answers, bStats, Asked, bMore]()
		{
			if (!*Holder)
			{
				*Holder = MakeUnique<FStatsRun>(Answers);
			}
			const FStatsRun& Run = **Holder;
			if (!Run.bDone && FPlatformTime::Seconds() < Run.Deadline)
			{
				return false;
			}
			Test->TestTrue(TEXT("Answers, and isn't busy afterwards"), Run.bDone && !Run.Service.IsBusy());
			Test->TestEqual(TEXT("Has an error only without stats"), Run.Error.IsEmpty(), bStats);
			Test->TestEqual(TEXT("Kills"), Run.Stats.Kills, int64(bStats ? 36 : 0));
			Test->TestTrue(FString::Printf(TEXT("Times asked: %d"), Run.Asked), Run.Asked == Asked || (bMore && Run.Asked > Asked));
			Holder->Reset();
			return true;
		}));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStatsServiceTest, "SweepSnipe.Game.MatchService.Stats", TestFlags)
bool FStatsServiceTest::RunTest(const FString& Parameters)
{
	ExpectStats(this, { { 200, StatsJson } }, true, 1);
	ExpectStats(this, { { 503, TEXT("{}") }, { 503, TEXT("{}") }, { 200, StatsJson } }, true, 3); // The database wakes up.
	ExpectStats(this, { { 503, TEXT("{}") } }, false, 2, true); // It doesn't.
	ExpectStats(this, { { 401, TEXT("{}") } }, false, 1);
	ExpectStats(this, { { 404, TEXT("") } }, false, 1);
	ExpectStats(this, { { 200, TEXT("{\"matches\":8}") } }, false, 1);
	return true;
}

namespace SweepSnipeMatchServiceTests
{
	constexpr const TCHAR* Searching = TEXT("{\"id\":\"a1\",\"status\":\"searching\"}");
	constexpr const TCHAR* SearchStarting = TEXT("{\"id\":\"a1\",\"status\":\"starting\"}");
	constexpr const TCHAR* SearchReady = TEXT("{\"id\":\"a1\",\"status\":\"ready\",\"code\":\"7K3M-Q2XP\",\"address\":\"20.1.2.3:7777\"}");
	constexpr const TCHAR* SearchFailed = TEXT("{\"id\":\"a1\",\"status\":\"failed\"}");

	/** Searches with a stand-in for the match service, which gives these answers in turn. */
	struct FSearchRun
	{
		TArray<FAnswer> Answers;
		int32 Begun = 0;
		int32 Asked = 0;
		int32 Deleted = 0;
		TSharedPtr<IHttpRouter> Router;
		TArray<FHttpRouteHandle> Routes;
		FString OldUrl;
		FMatchSearch Search;
		bool bDone = false;
		FText Error;
		FMatchInfo Match;
		double Deadline = FPlatformTime::Seconds() + TimeoutSeconds;

		explicit FSearchRun(TArray<FAnswer> InAnswers) : Answers(MoveTemp(InAnswers))
		{
			Router = FHttpServerModule::Get().GetHttpRouter(Port, true);
			auto Answer = [this](const FHttpResultCallback& OnComplete)
			{
				const FAnswer& Next = Answers[FMath::Min(Begun + Asked, Answers.Num()) - 1];
				TUniquePtr<FHttpServerResponse> Response = FHttpServerResponse::Create(FString(Next.Json), TEXT("application/json"));
				Response->Code = EHttpServerResponseCodes(Next.Status);
				OnComplete(MoveTemp(Response));
				return true;
			};
			Routes.Add(Router->BindRoute(FHttpPath(TEXT("/search")), EHttpServerRequestVerbs::VERB_POST, FHttpRequestHandler::CreateLambda([this, Answer](const FHttpServerRequest&, const FHttpResultCallback& OnComplete)
			{
				++Begun;
				return Answer(OnComplete);
			})));
			Routes.Add(Router->BindRoute(FHttpPath(TEXT("/search/a1")), EHttpServerRequestVerbs::VERB_GET, FHttpRequestHandler::CreateLambda([this, Answer](const FHttpServerRequest&, const FHttpResultCallback& OnComplete)
			{
				++Asked;
				return Answer(OnComplete);
			})));
			Routes.Add(Router->BindRoute(FHttpPath(TEXT("/search/a1")), EHttpServerRequestVerbs::VERB_DELETE, FHttpRequestHandler::CreateLambda([this](const FHttpServerRequest&, const FHttpResultCallback& OnComplete)
			{
				++Deleted;
				OnComplete(FHttpServerResponse::Create(FString(), TEXT("application/json")));
				return true;
			})));
			FHttpServerModule::Get().StartAllListeners();
			OldUrl = USweepSnipeSettings::Get().EditorMatchServiceUrl;
			GetMutableDefault<USweepSnipeSettings>()->EditorMatchServiceUrl = FString::Printf(TEXT("http://127.0.0.1:%u"), Port);
			Search.AskSeconds = 0.1;
			Search.Start([this](const FText& InError, const FMatchInfo& InMatch)
			{
				bDone = true;
				Error = InError;
				Match = InMatch;
			});
		}

		~FSearchRun()
		{
			Search.Cancel();
			GetMutableDefault<USweepSnipeSettings>()->EditorMatchServiceUrl = OldUrl;
			for (const FHttpRouteHandle& Route : Routes)
			{
				Router->UnbindRoute(Route);
			}
		}
	};

	/** Expects a match, or an error, after beginning and asking this many times. */
	void ExpectSearch(FAutomationTestBase* Test, TArray<FAnswer> Answers, bool bMatch, int32 Begun, int32 Asked)
	{
		const TSharedRef<TUniquePtr<FSearchRun>> Holder = MakeShared<TUniquePtr<FSearchRun>>();
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Test, Holder, Answers, bMatch, Begun, Asked]()
		{
			if (!*Holder)
			{
				*Holder = MakeUnique<FSearchRun>(Answers);
			}
			const FSearchRun& Run = **Holder;
			if (!Run.bDone && FPlatformTime::Seconds() < Run.Deadline)
			{
				return false;
			}
			Test->TestTrue(TEXT("Answers, and isn't busy afterwards"), Run.bDone && !Run.Search.IsBusy());
			Test->TestEqual(TEXT("Has an error only without a match"), Run.Error.IsEmpty(), bMatch);
			Test->TestEqual(TEXT("Address"), Run.Match.Address, FString(bMatch ? TEXT("20.1.2.3:7777") : TEXT("")));
			Test->TestEqual(TEXT("Is matchmade"), Run.Match.bMatchmade, bMatch);
			Test->TestEqual(TEXT("Searches begun"), Run.Begun, Begun);
			Test->TestEqual(TEXT("Times asked"), Run.Asked, Asked);
			Holder->Reset();
			return true;
		}));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMatchSearchTest, "SweepSnipe.Game.MatchService.Search", TestFlags)
bool FMatchSearchTest::RunTest(const FString& Parameters)
{
	ExpectSearch(this, { { 200, Searching }, { 200, Searching }, { 500, TEXT("{}") }, { 200, SearchStarting }, { 200, SearchReady } }, true, 1, 4);
	ExpectSearch(this, { { 200, Searching }, { 200, SearchFailed } }, false, 1, 1);
	ExpectSearch(this, { { 401, TEXT("{}") } }, false, 1, 0);
	ExpectSearch(this, { { 200, TEXT("{\"id\":\"../stats\",\"status\":\"searching\"}") } }, false, 1, 0);
	ExpectSearch(this, { { 200, Searching }, { 404, TEXT("") }, { 200, Searching }, { 200, SearchReady } }, true, 2, 2); // The service has restarted.
	ExpectSearch(this, { { 200, Searching }, { 500, TEXT("{}") } }, false, 1, 5); // It's down.

	const TSharedRef<TUniquePtr<FSearchRun>> Holder = MakeShared<TUniquePtr<FSearchRun>>();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Holder]()
	{
		if (!*Holder)
		{
			*Holder = MakeUnique<FSearchRun>(TArray<FAnswer>{ { 200, Searching } });
		}
		FSearchRun& Run = **Holder;
		if (Run.Asked < 1 && FPlatformTime::Seconds() < Run.Deadline)
		{
			return false;
		}
		Run.Search.Cancel();
		TestFalse(TEXT("Stopped"), Run.Search.IsBusy());
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, Holder]()
	{
		TestTrue(TEXT("Tells the service, and doesn't answer"), (*Holder)->Deleted == 1 && !(*Holder)->bDone);
		Holder->Reset();
	}, 1.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStatsTableTest, "SweepSnipe.Game.StatsTable", TestFlags)
bool FStatsTableTest::RunTest(const FString& Parameters)
{
	FPlayerStats Stats;
	if (!TestTrue(TEXT("Reads the service's answer"), FStatsService::Parse(StatsJson, Stats)))
	{
		return false;
	}
	TestEqual(TEXT("Rating"), Stats.Rating, int64(1234));
	auto Join = [](const TArray<SweepSnipe::StatsTable::FLine>& Lines)
	{
		return FString::JoinBy(Lines, TEXT("; "), [](const SweepSnipe::StatsTable::FLine& Line) { return Line.Label.ToString() + TEXT(" ") + Line.Value.ToString(); });
	};
	TestEqual(TEXT("Overall"), Join(SweepSnipe::StatsTable::Overall(Stats)),
		FString(TEXT("Matches 8; Wins 6; Win rate 75%; Time played 1 h 23 min; Kills 36; Deaths 24; Kills per death 1.50; Rifle accuracy 25%")));
	TestEqual(TEXT("By weapon"), Join(SweepSnipe::StatsTable::KillsByWeapon(Stats)),
		FString(TEXT("Rifle 20; Rifle, to the head 15; Sticky grenade 7; Rocket launcher 5; Melee 4")));
	const TArray<SweepSnipe::StatsTable::FLine> Empty = SweepSnipe::StatsTable::Overall(FPlayerStats());
	TestTrue(TEXT("No rates without anything to work them out from"), Empty[2].Value.ToString() == TEXT("-") && Empty[6].Value.ToString() == TEXT("-") && Empty[7].Value.ToString() == TEXT("-"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLeaderboardTest, "SweepSnipe.Game.MatchService.Leaderboard", TestFlags)
bool FLeaderboardTest::RunTest(const FString& Parameters)
{
	FLeaderboard Board;
	if (!TestTrue(TEXT("Reads the service's answer"), FStatsService::Parse(LeaderboardJson, Board)) || !TestEqual(TEXT("Rows"), Board.Top.Num(), 2))
	{
		return false;
	}
	TestTrue(TEXT("Own place"), Board.Own && Board.Own->Place == 2 && Board.Own->Rating == 1180);
	TestEqual(TEXT("Shows it"), SweepSnipe::LeaderboardTable::OwnPlace(Board).ToString(), FString(TEXT("#2 of 2")));
	TestTrue(TEXT("First"), Board.Top[0].Place == 1 && Board.Top[0].Name == TEXT("Ann") && Board.Top[0].Rating == 1220 && !Board.Top[0].bYou);
	TestTrue(TEXT("Second, without a name"), Board.Top[1].Place == 2 && Board.Top[1].Name.IsEmpty() && Board.Top[1].bYou);
	TestTrue(TEXT("Nobody has a place"), FStatsService::Parse(TEXT("{\"players\":0,\"top\":[]}"), Board) && !Board.Own && Board.Top.IsEmpty());
	for (const TCHAR* Nonsense : { TEXT(""), TEXT("{}"), TEXT("{\"players\":1}"), TEXT("{\"players\":1,\"top\":[1]}"), TEXT("{\"players\":1,\"top\":[{\"place\":1}]}") })
	{
		TestFalse(FString::Printf(TEXT("Refuses %s"), Nonsense), FStatsService::Parse(Nonsense, Board));
	}

	// Asks for it where the service has it.
	struct FAsk
	{
		TSharedPtr<IHttpRouter> Router = FHttpServerModule::Get().GetHttpRouter(Port, true);
		FHttpRouteHandle Route;
		FString OldUrl = USweepSnipeSettings::Get().EditorMatchServiceUrl;
		FStatsService Service;
		bool bDone = false;
		int32 Players = 0;
		double Deadline = FPlatformTime::Seconds() + TimeoutSeconds;

		FAsk()
		{
			Route = Router->BindRoute(FHttpPath(TEXT("/leaderboard")), EHttpServerRequestVerbs::VERB_GET, FHttpRequestHandler::CreateLambda([](const FHttpServerRequest&, const FHttpResultCallback& OnComplete)
			{
				OnComplete(FHttpServerResponse::Create(FString(LeaderboardJson), TEXT("application/json")));
				return true;
			}));
			FHttpServerModule::Get().StartAllListeners();
			GetMutableDefault<USweepSnipeSettings>()->EditorMatchServiceUrl = FString::Printf(TEXT("http://127.0.0.1:%u"), Port);
			Service.GetLeaderboard([this](const FText& Error, const FLeaderboard& Answer)
			{
				bDone = Error.IsEmpty();
				Players = Answer.Players;
			});
		}

		~FAsk()
		{
			Service.Cancel();
			GetMutableDefault<USweepSnipeSettings>()->EditorMatchServiceUrl = OldUrl;
			Router->UnbindRoute(Route);
		}
	};
	const TSharedRef<TUniquePtr<FAsk>> Holder = MakeShared<TUniquePtr<FAsk>>();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Holder]()
	{
		if (!*Holder)
		{
			*Holder = MakeUnique<FAsk>();
		}
		if ((*Holder)->Service.IsBusy() && FPlatformTime::Seconds() < (*Holder)->Deadline)
		{
			return false;
		}
		TestTrue(TEXT("Gets it from the service"), (*Holder)->bDone && (*Holder)->Players == 2);
		Holder->Reset();
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGlobeTest, "SweepSnipe.Game.Globe", TestFlags)
bool FGlobeTest::RunTest(const FString& Parameters)
{
	// As the match service answers (PlacesTests.cs has the same).
	FGlobeDots Dots;
	TestTrue(TEXT("Reads dots"), FStatsService::Parse(TEXT("{\"dots\":[{\"latitude\":40.1,\"longitude\":-75.2,\"weight\":1}]}"), Dots));
	TestTrue(TEXT("Where it is"), Dots.Dots.Num() == 1 && Dots.Dots[0].Latitude == 40.1 && Dots.Dots[0].Longitude == -75.2 && Dots.Dots[0].Weight == 1.f);
	TestTrue(TEXT("There may be none"), FStatsService::Parse(TEXT("{\"dots\":[]}"), Dots) && Dots.Dots.IsEmpty());
	TestFalse(TEXT("Not half a dot"), FStatsService::Parse(TEXT("{\"dots\":[{\"latitude\":40.1}]}"), Dots));

	constexpr float Aspect = 16.f / 9.f;
	const FVector2f Center(Aspect - 0.52f, 0.38f);
	const float Turn = FMath::DegreesToRadians(-75.f);
	const FGlobePoint Middle = FGlobePoint::At(22.0, -75.0, Turn, 1.f, Aspect);
	TestTrue(TEXT("The axis tips the 22nd parallel to the middle"), Middle.Position.Equals(Center, 0.001f) && FMath::IsNearlyEqual(Middle.Facing, 1.f, 0.001f));
	TestTrue(TEXT("The other side is out of sight"), FGlobePoint::At(-22.0, 105.0, Turn, 1.f, Aspect).Facing < -0.99f);
	const FVector2f Pole = FGlobePoint::At(90.0, 0.0, Turn, 1.f, Aspect).Position - Center;
	TestTrue(TEXT("The North Pole leans to the left"), Pole.Y < -0.5f && Pole.X < -0.1f);
	TestTrue(TEXT("East is to the right"), FGlobePoint::At(22.0, -65.0, Turn, 1.f, Aspect).Position.X > Center.X);
	TestTrue(TEXT("What faces away is at the edge"), FMath::IsNearlyEqual((FGlobePoint::At(0.0, 15.0, Turn, 1.f, Aspect).Position - Center).Size(), 0.64f, 0.001f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerRankTest, "SweepSnipe.Game.PlayerRank", TestFlags)
bool FPlayerRankTest::RunTest(const FString& Parameters)
{
	const TPair<int64, const TCHAR*> Expected[] = {
		{ -50, TEXT("Recruit") }, { 1049, TEXT("Recruit") }, { 1050, TEXT("Apprentice") }, { 1075, TEXT("Apprentice, grade 2") }, { 1199, TEXT("Corporal, grade 2") },
		{ 1200, TEXT("Sergeant") }, { 1224, TEXT("Sergeant") }, { 1350, TEXT("Master Sergeant") }, { 1375, TEXT("Lieutenant") }, { 1450, TEXT("First Lieutenant") },
		{ 2049, TEXT("General, grade 3") }, { 2050, TEXT("5 Star General") }, { 5000, TEXT("5 Star General") },
	};
	for (const TPair<int64, const TCHAR*>& Pair : Expected)
	{
		TestEqual(FString::Printf(TEXT("Rank at %lld"), Pair.Key), FPlayerRank::Of(Pair.Key).Name.ToString(), FString(Pair.Value));
	}
	auto InParts = [](int64 Rating) { return FPlayerRank::Of(Rating).Title.ToString() + TEXT("/") + FPlayerRank::Of(Rating).GradeText.ToString(); };
	TestEqual(TEXT("The first grade in parts"), InParts(1200), FString(TEXT("Sergeant/Grade 1")));
	TestEqual(TEXT("A later one"), InParts(1324), FString(TEXT("Gunnery Sergeant/Grade 2")));
	TestEqual(TEXT("A fourth has its own name"), InParts(1350), FString(TEXT("Master Sergeant/")));
	TestEqual(TEXT("The only one"), InParts(1000), FString(TEXT("Recruit/")));
	TestTrue(TEXT("No change"), FPlayerRank::ChangeText(0).IsEmpty());
	TestEqual(TEXT("Signs"), FPlayerRank::ChangeText(20).ToString() + FPlayerRank::ChangeText(-7).ToString(), FString(TEXT("+20-7")));
	TestEqual(TEXT("Ranks"), FPlayerRank::GetAll().Num(), 42);
	for (const FPlayerRank& Rank : FPlayerRank::GetAll())
	{
		TestTrue(Rank.Icon.ToString() + TEXT(" has a file"), FPaths::FileExists(FPaths::ProjectContentDir() / TEXT("SweepSnipe/UI") / Rank.Icon.ToString() + TEXT(".svg")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRatingChangeMomentTest, "SweepSnipe.Game.RatingAnimation", TestFlags)
bool FRatingChangeMomentTest::RunTest(const FString& Parameters)
{
	using FMoment = FRatingChangeMoment;
	constexpr float End = FMoment::CountFrom + FMoment::CountSeconds;
	auto Icon = [](const FPlayerRank* Rank) { return Rank ? Rank->Icon.ToString() : FString(); };

	const FMoment Before = FMoment::At(1240, 20, 0.f);
	TestTrue(TEXT("Starts from the old rating"), Before.Rating == 1220 && Icon(Before.Rank) == TEXT("RankSergeant1") && !Before.OldRank && FMath::IsNearlyEqual(Before.Progress, 0.8f));
	const FMoment After = FMoment::At(1240, 20, End);
	TestTrue(TEXT("Ends at the new one, promoted"), After.Rating == 1240 && Icon(After.Rank) == TEXT("RankSergeant2") && Icon(After.OldRank) == TEXT("RankSergeant1") && FMath::IsNearlyEqual(After.Progress, 0.6f));
	const FMoment Down = FMoment::At(1180, -20, End);
	TestTrue(TEXT("Demoted"), Down.Rating == 1180 && Icon(Down.Rank) == TEXT("RankCorporal2") && Icon(Down.OldRank) == TEXT("RankSergeant1"));
	const FMoment Same = FMoment::At(1220, 20, End);
	TestTrue(TEXT("The same rank"), Same.Rating == 1220 && !Same.OldRank);
	TestEqual(TEXT("Two ranks up: from the one between"), Icon(FMoment::At(1250, 40, End).OldRank), FString(TEXT("RankSergeant2")));
	TestTrue(TEXT("At the bottom"), FMoment::At(1040, 20, End).Progress > 0.5f && FMoment::At(-50, -20, End).Progress == 0.f);
	TestEqual(TEXT("At the top"), FMoment::At(2100, 20, End).Progress, 1.f);

	for (const TPair<int64, int32>& Case : { TPair<int64, int32>(1250, 40), TPair<int64, int32>(1185, -40), TPair<int64, int32>(1200, 20), TPair<int64, int32>(1199, -1) })
	{
		FMoment Last = FMoment::At(Case.Key, Case.Value, 0.f);
		for (float Time = 0.01f; Time < End + 1.f; Time += 0.01f)
		{
			const FMoment Now = FMoment::At(Case.Key, Case.Value, Time);
			if ((Now.Rating - Last.Rating) * Case.Value < 0 || (Now.Rank != Last.Rank && (Now.OldRank != Last.Rank || Now.RankAge > 0.02f)))
			{
				AddError(FString::Printf(TEXT("%lld by %d goes wrong at %.2f s"), Case.Key, Case.Value, Time));
				break;
			}
			Last = Now;
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

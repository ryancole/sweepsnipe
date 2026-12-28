// Copyright Epic Games, Inc. All Rights Reserved.

// Only the editor has the HTTP server.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "HttpPath.h"
#include "HttpServerModule.h"
#include "HttpServerRequest.h"
#include "HttpServerResponse.h"
#include "IHttpRouter.h"
#include "Misc/AutomationTest.h"
#include "Online/MatchService.h"
#include "Settings/SweepSnipeSettings.h"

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
				Service.Create(FSoftObjectPath(TEXT("/Game/Maps/Drydock.Drydock")), FBotOptions(), OnDone);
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
		Test->TestEqual(TEXT("Times asked"), Run->Asked, 1);
		return true;
	}));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMatchServicePassTest, "SweepSnipe.Game.MatchService.GetsAPass", TestFlags)
bool FMatchServicePassTest::RunTest(const FString& Parameters)
{
	ExpectPass(this, { 200, TEXT("{\"pass\":\"76561198000000001-A5\"}") }, true, TEXT("76561198000000001-A5"));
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
	TestEqual(TEXT("A pass"), FMatchService::ParsePass(TEXT("{\"pass\":\"1-A5\"}")), FString(TEXT("1-A5")));
	TestEqual(TEXT("Can't add options to the URL"), FMatchService::ParsePass(TEXT("{\"pass\":\"1-A5?Name=x\"}")), FString());
	TestEqual(TEXT("Not JSON"), FMatchService::ParsePass(TEXT("oops")), FString());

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

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

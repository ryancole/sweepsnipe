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

		explicit FRun(TArray<FAnswer> InAnswers, bool bJoin = false) : Answers(MoveTemp(InAnswers))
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
			if (bJoin)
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

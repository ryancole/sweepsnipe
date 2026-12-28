// Copyright Epic Games, Inc. All Rights Reserved.

#include "Online/ResultReporter.h"
#include "Game/PlayerPass.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/SecureHash.h"
#include "Online/RatingReader.h"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeResults, Log, All);

namespace
{
	/** Long enough for the service to try the database. */
	constexpr float TimeoutSeconds = 40.f;

	/** What became of a result. Also straight to the output, as Shipping builds don't log. */
	void Say(const FString& What)
	{
		UE_LOG(LogSweepSnipeResults, Log, TEXT("%s"), *What);
#if UE_BUILD_SHIPPING
		printf("SWEEPSNIPE RESULT %s\n", TCHAR_TO_UTF8(*What));
		fflush(stdout);
#endif
	}
}

namespace SweepSnipe
{
	FResultReporter::FResultReporter(FParams InParams) : Params(MoveTemp(InParams))
	{
		Params.Url.RemoveFromEnd(TEXT("/"));
	}

	FResultReporter::~FResultReporter()
	{
		FTSTicker::RemoveTicker(TickHandle);
		if (Request)
		{
			Request->OnProcessRequestComplete().Unbind();
			Request->CancelRequest();
		}
	}

	FResultReporter::FParams FResultReporter::ParamsFromEnvironment()
	{
		FParams Params;
		Params.Url = FPlatformMisc::GetEnvironmentVariable(TEXT("SWEEPSNIPE_SERVICE_URL"));
		Params.Code = FPlatformMisc::GetEnvironmentVariable(TEXT("SWEEPSNIPE_MATCH_CODE"));
		Params.Key = PlayerPass::GetKey();
		return Params;
	}

	FString FResultReporter::Sign(const FString& Json, const FString& Key)
	{
		const FTCHARToUTF8 KeyBytes(*Key);
		const FTCHARToUTF8 JsonBytes(*Json);
		uint8 Signature[FSHA1::DigestSize];
		FSHA1::HMACBuffer(KeyBytes.Get(), KeyBytes.Length(), JsonBytes.Get(), JsonBytes.Length(), Signature);
		return BytesToHex(Signature, FSHA1::DigestSize);
	}

	void FResultReporter::Add(const FString& Json)
	{
		if (Params.Url.IsEmpty() || Params.Code.IsEmpty() || Params.Key.IsEmpty())
		{
			UE_LOG(LogSweepSnipeResults, Log, TEXT("Not reported, as there's no match service: %s"), *Json);
			return;
		}
		Queue.Add({ Json, FPlatformTime::Seconds() + Params.GiveUpSeconds });
		if (!TickHandle.IsValid())
		{
			TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FResultReporter::Tick), 0.1f);
		}
	}

	bool FResultReporter::Tick(float DeltaSeconds)
	{
		if (Request)
		{
			return true;
		}
		const double Now = FPlatformTime::Seconds();
		while (!Queue.IsEmpty() && Now >= Queue[0].GiveUpTime)
		{
			Say(TEXT("lost: ") + Queue[0].Json);
			Queue.RemoveAt(0);
		}
		if (Queue.IsEmpty())
		{
			TickHandle.Reset();
			return false;
		}
		if (Now >= NextTryTime)
		{
			Send();
		}
		return true;
	}

	void FResultReporter::Send()
	{
		const FString& Json = Queue[0].Json;
		Request = FHttpModule::Get().CreateRequest().ToSharedPtr();
		Request->SetVerb(TEXT("POST"));
		Request->SetURL(FString::Printf(TEXT("%s/matches/%s/results"), *Params.Url, *Params.Code));
		Request->SetTimeout(TimeoutSeconds);
		Request->SetActivityTimeout(TimeoutSeconds);
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		Request->SetHeader(TEXT("X-SweepSnipe-Signature"), Sign(Json, Params.Key));
		Request->SetContentAsString(Json);
		// The destructor unbinds this.
		Request->OnProcessRequestComplete().BindLambda([this](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
		{
			Request.Reset();
			HandleAnswer(bConnected && Response.IsValid() ? Response->GetResponseCode() : 0);
		});
		Request->ProcessRequest();
	}

	void FResultReporter::HandleAnswer(int32 Status)
	{
		if (Status >= 200 && Status < 300)
		{
			Say(TEXT("sent"));
			Queue.RemoveAt(0);
			if (OnSent)
			{
				OnSent();
			}
		}
		else if (Status >= 400 && Status < 500 && Status != 408 && Status != 429)
		{
			// It won't change its mind.
			Say(FString::Printf(TEXT("refused with %d: %s"), Status, *Queue[0].Json));
			Queue.RemoveAt(0);
		}
		else
		{
			UE_LOG(LogSweepSnipeResults, Log, TEXT("The match service answers %d: trying again"), Status);
			NextTryTime = FPlatformTime::Seconds() + Params.RetrySeconds;
		}
	}
}

bool UResultReporterSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return IsRunningDedicatedServer();
}

void UResultReporterSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Reporter = MakeUnique<SweepSnipe::FResultReporter>(SweepSnipe::FResultReporter::ParamsFromEnvironment());
	Ratings = MakeShared<SweepSnipe::FRatingReader>(SweepSnipe::FResultReporter::ParamsFromEnvironment());
	// Both belong to this, which outlives them.
	Ratings->OnRating = [this](const FString& Account, int32 Rating) { OnRating.Broadcast(Account, Rating); };
	Reporter->OnSent = [this]()
	{
		Ratings->Forget();
		OnRatingsChanged.Broadcast();
	};
}

void UResultReporterSubsystem::Deinitialize()
{
	Reporter.Reset();
	Ratings.Reset();
	Super::Deinitialize();
}

void UResultReporterSubsystem::Add(const FString& Json)
{
	if (Reporter)
	{
		Reporter->Add(Json);
	}
}

void UResultReporterSubsystem::AskRating(const FString& Account)
{
	if (Ratings)
	{
		Ratings->Ask(Account);
	}
}

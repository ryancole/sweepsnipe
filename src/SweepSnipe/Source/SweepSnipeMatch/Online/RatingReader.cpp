// Copyright Epic Games, Inc. All Rights Reserved.

#include "Online/RatingReader.h"
#include "Dom/JsonObject.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeRatings, Log, All);

namespace
{
	/** Long enough for the service to try the database. */
	constexpr float RatingTimeoutSeconds = 40.f;
}

namespace SweepSnipe
{
	FRatingReader::FRatingReader(FResultReporter::FParams InParams) : Params(MoveTemp(InParams))
	{
		Params.Url.RemoveFromEnd(TEXT("/"));
	}

	FRatingReader::~FRatingReader()
	{
		FTSTicker::RemoveTicker(TickHandle);
		if (Request)
		{
			Request->OnProcessRequestComplete().Unbind();
			Request->CancelRequest();
		}
	}

	void FRatingReader::Ask(const FString& Account)
	{
		if (Account.IsEmpty() || Params.Url.IsEmpty() || Params.Code.IsEmpty() || Params.Key.IsEmpty())
		{
			return;
		}
		if (const int32* Rating = Known.Find(Account))
		{
			if (OnRating)
			{
				OnRating(Account, *Rating);
			}
			return;
		}
		// The one being asked about now may get an answer from before a match, so that doesn't count.
		for (int32 Index = Request ? 1 : 0; Index < Queue.Num(); ++Index)
		{
			if (Queue[Index].Account == Account)
			{
				return;
			}
		}
		Queue.Add({ Account, FPlatformTime::Seconds() + Params.GiveUpSeconds });
		if (!TickHandle.IsValid())
		{
			TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FRatingReader::Tick), 0.1f);
		}
	}

	bool FRatingReader::Tick(float DeltaSeconds)
	{
		if (Request)
		{
			return true;
		}
		const double Now = FPlatformTime::Seconds();
		Queue.RemoveAll([Now](const FQuestion& Question) { return Now >= Question.GiveUpTime; });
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

	void FRatingReader::Send()
	{
		const FString Json = FString::Printf(TEXT("{\"account\":\"%s\"}"), *Queue[0].Account); // Digits only: PlayerPass checked it.
		Request = FHttpModule::Get().CreateRequest().ToSharedPtr();
		Request->SetVerb(TEXT("POST"));
		Request->SetURL(FString::Printf(TEXT("%s/matches/%s/ratings"), *Params.Url, *Params.Code));
		Request->SetTimeout(RatingTimeoutSeconds);
		Request->SetActivityTimeout(RatingTimeoutSeconds);
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		Request->SetHeader(TEXT("X-SweepSnipe-Signature"), FResultReporter::Sign(Json, Params.Key));
		Request->SetContentAsString(Json);
		// The destructor unbinds this.
		Request->OnProcessRequestComplete().BindLambda([this](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
		{
			Request.Reset();
			const int32 Status = bConnected && Response.IsValid() ? Response->GetResponseCode() : 0;
			HandleAnswer(Status, Status ? Response->GetContentAsString() : FString());
		});
		Request->ProcessRequest();
	}

	void FRatingReader::HandleAnswer(int32 Status, const FString& Content)
	{
		if (Status == 0 || Status == 408 || Status == 429 || Status >= 500)
		{
			UE_LOG(LogSweepSnipeRatings, Log, TEXT("The match service answers %d: trying again"), Status);
			NextTryTime = FPlatformTime::Seconds() + Params.RetrySeconds;
			return;
		}
		const FString Account = Queue[0].Account;
		Queue.RemoveAt(0);
		TSharedPtr<FJsonObject> Object;
		int32 Rating = 0;
		if (Status != 200 || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Content), Object) || !Object.IsValid() || !Object->TryGetNumberField(TEXT("rating"), Rating))
		{
			UE_LOG(LogSweepSnipeRatings, Log, TEXT("No rating: the match service answers %d"), Status);
			return;
		}
		// Asked for again meanwhile: this one may be out of date.
		if (!Queue.ContainsByPredicate([&Account](const FQuestion& Question) { return Question.Account == Account; }))
		{
			Known.Add(Account, Rating);
		}
		if (OnRating)
		{
			OnRating(Account, Rating);
		}
	}
}

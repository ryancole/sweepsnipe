// Copyright Epic Games, Inc. All Rights Reserved.

#include "Online/MatchService.h"
#include "Dom/JsonObject.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Online/JoinCode.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#define LOCTEXT_NAMESPACE "SweepSnipeMatchService"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeMatchService, Log, All);

namespace
{
	/** Longer than the service gives a server to start. */
	constexpr float TimeoutSeconds = 90.f;

	FString BaseUrl()
	{
		FString Url = USweepSnipeSettings::Get().MatchServiceUrl;
		FParse::Value(FCommandLine::Get(), TEXT("MatchService="), Url);
		Url.RemoveFromEnd(TEXT("/"));
		return Url;
	}

	FText ErrorFor(int32 Status)
	{
		switch (Status)
		{
		case 404: return LOCTEXT("NoSuchMatch", "There's no match with that code. It may have ended.");
		case 503: return LOCTEXT("Full", "Every server is taken. Try again in a few minutes.");
		default: return LOCTEXT("Failed", "The match service couldn't start a match.");
		}
	}
}

FMatchService::~FMatchService()
{
	Cancel();
}

void FMatchService::Create(const FSoftObjectPath& Map, const FBotOptions& Bots, FOnMatch OnDone)
{
	FString Body;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Body);
	Writer->WriteObjectStart();
	Writer->WriteValue(TEXT("map"), Map.GetAssetName());
	Writer->WriteValue(TEXT("bots"), Bots.Count);
	Writer->WriteValue(TEXT("botDifficulty"), StaticEnum<EBotDifficulty>()->GetNameStringByValue(int64(Bots.Difficulty)));
	Writer->WriteObjectEnd();
	Writer->Close();
	Send(TEXT("POST"), TEXT("/matches"), Body, MoveTemp(OnDone));
}

void FMatchService::Find(const FString& Code, FOnMatch OnDone)
{
	Send(TEXT("GET"), TEXT("/matches/") + Code, FString(), MoveTemp(OnDone));
}

void FMatchService::Cancel()
{
	if (Request.IsValid())
	{
		const TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Old = MoveTemp(Request);
		Request.Reset();
		Old->OnProcessRequestComplete().Unbind();
		Old->CancelRequest();
	}
}

void FMatchService::Send(const TCHAR* Verb, const FString& Path, const FString& Body, FOnMatch OnDone)
{
	Cancel();
	const FString Url = BaseUrl() + Path;
	UE_LOG(LogSweepSnipeMatchService, Log, TEXT("%s %s %s"), Verb, *Url, *Body);
	Request = FHttpModule::Get().CreateRequest().ToSharedPtr();
	Request->SetVerb(Verb);
	Request->SetURL(Url);
	Request->SetTimeout(TimeoutSeconds);
	Request->SetActivityTimeout(TimeoutSeconds); // It says nothing while the server starts.
	if (!Body.IsEmpty())
	{
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		Request->SetContentAsString(Body);
	}
	// Cancel, which the destructor calls too, unbinds this.
	Request->OnProcessRequestComplete().BindLambda([this, OnDone = MoveTemp(OnDone)](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
	{
		const FOnMatch Done = OnDone; // Outlives the request, and lets it start another.
		Request.Reset();
		const int32 Status = bConnected && Response.IsValid() ? Response->GetResponseCode() : 0;
		UE_LOG(LogSweepSnipeMatchService, Log, TEXT("Answer %d: %s"), Status, Status ? *Response->GetContentAsString().Left(300) : TEXT("none"));
		FMatchInfo Match;
		if (Status == 0)
		{
			Done(LOCTEXT("Unreachable", "The match service isn't answering."), Match);
		}
		else if (Status < 200 || Status >= 300 || !ParseMatch(Response->GetContentAsString(), Match))
		{
			Done(ErrorFor(Status), Match);
		}
		else
		{
			Done(FText::GetEmpty(), Match);
		}
	});
	Request->ProcessRequest();
}

bool FMatchService::ParseMatch(const FString& Json, FMatchInfo& OutMatch)
{
	TSharedPtr<FJsonObject> Object;
	FString Code;
	FString Address;
	return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Object) && Object.IsValid()
		&& Object->TryGetStringField(TEXT("code"), Code) && SweepSnipe::JoinCode::Normalize(Code, OutMatch.Code)
		&& Object->TryGetStringField(TEXT("address"), Address) && USweepSnipeTravelSubsystem::NormalizeAddress(Address, OutMatch.Address);
}

#undef LOCTEXT_NAMESPACE

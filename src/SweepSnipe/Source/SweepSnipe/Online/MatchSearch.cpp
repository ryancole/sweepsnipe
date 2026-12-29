// Copyright Epic Games, Inc. All Rights Reserved.

#include "Online/MatchSearch.h"
#include "Algo/AnyOf.h"
#include "Dom/JsonObject.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Online/SteamTicket.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#define LOCTEXT_NAMESPACE "SweepSnipeMatchSearch"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeMatchSearch, Log, All);

namespace
{
	/** The service gives Steam 10 s to answer. */
	constexpr float BeginTimeoutSeconds = 20.f;
	/** Short, as the service forgets a game it hasn't heard from for 15 s. */
	constexpr float AskTimeoutSeconds = 5.f;
	constexpr double TicketSeconds = 10.0;
	/** A few lost answers don't matter. */
	constexpr int32 MaxMisses = 5;
	constexpr int32 MaxRestarts = 3;

	FText ErrorFor(int32 Code, bool bSentTicket)
	{
		switch (Code)
		{
		case 0: return LOCTEXT("Unreachable", "The match service isn't answering.");
		case 401: return bSentTicket ? LOCTEXT("BadTicket", "Steam couldn't confirm who you are. Restart Steam and the game, then try again.")
			: LOCTEXT("NeedsSteam", "You need to be signed in to Steam to play. Sign in, then restart the game.");
		case 403: return LOCTEXT("NotAllowed", "Your Steam account can't search for matches yet. You can still join them with a code.");
		case 429: return LOCTEXT("TooMany", "Too many searches. Wait a while, then try again.");
		case 502: return LOCTEXT("SteamDown", "Steam isn't answering. Try again in a few minutes.");
		default: return LOCTEXT("Failed", "The match service can't look for an opponent right now. Try again in a few minutes.");
		}
	}
}

FMatchSearch::~FMatchSearch()
{
	Cancel();
}

void FMatchSearch::Start(FOnMatch InOnDone)
{
	Cancel();
	OnDone = MoveTemp(InOnDone);
	StartTime = FPlatformTime::Seconds();
	Begin();
}

void FMatchSearch::Cancel()
{
	Drop();
	Reset();
}

void FMatchSearch::Drop()
{
	if (Id.IsEmpty())
	{
		return;
	}
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Delete = FHttpModule::Get().CreateRequest();
	Delete->SetVerb(TEXT("DELETE"));
	Delete->SetURL(FMatchService::GetUrl() + TEXT("/search/") + Id);
	Delete->ProcessRequest(); // Whatever the answer.
	Id.Reset();
}

void FMatchSearch::Reset()
{
	OnDone.Reset();
	FTSTicker::RemoveTicker(WaitHandle);
	WaitHandle.Reset();
	if (Request.IsValid())
	{
		const TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Old = MoveTemp(Request);
		Request.Reset();
		Old->OnProcessRequestComplete().Unbind();
		Old->CancelRequest();
	}
	Ticket.Reset();
	Id.Reset();
	Status = ESearchStatus::Searching;
	Misses = 0;
	Restarts = 0;
}

void FMatchSearch::Finish(const FText& Error, const FMatchInfo& Match)
{
	if (!Error.IsEmpty())
	{
		Drop();
	}
	const FOnMatch Done = MoveTemp(OnDone); // Outlives the request, and lets it start another.
	Reset();
	Done(Error, Match);
}

void FMatchSearch::Begin()
{
	Id.Reset();
	Status = ESearchStatus::Searching;
	Ticket = FMatchService::RequestTicket();
	// Reset, which the destructor calls too, removes this.
	WaitHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this, Deadline = FPlatformTime::Seconds() + TicketSeconds](float)
	{
		if (Ticket && !Ticket->IsDone() && FPlatformTime::Seconds() < Deadline)
		{
			return true;
		}
		WaitHandle.Reset();
		Send(TEXT("POST"), TEXT("/search"));
		return false;
	}));
}

void FMatchSearch::Send(const TCHAR* Verb, const FString& Path)
{
	Request = FHttpModule::Get().CreateRequest().ToSharedPtr();
	Request->SetVerb(Verb);
	Request->SetURL(FMatchService::GetUrl() + Path);
	const float Timeout = Id.IsEmpty() ? BeginTimeoutSeconds : AskTimeoutSeconds;
	Request->SetTimeout(Timeout);
	Request->SetActivityTimeout(Timeout);
	if (Ticket && !Ticket->GetHex().IsEmpty())
	{
		Request->SetHeader(TEXT("Authorization"), TEXT("Steam ") + Ticket->GetHex());
	}
	// Reset, which the destructor calls too, unbinds this.
	Request->OnProcessRequestComplete().BindLambda([this](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
	{
		Request.Reset();
		const int32 Code = bConnected && Response.IsValid() ? Response->GetResponseCode() : 0;
		HandleAnswer(Code, Code ? Response->GetContentAsString() : FString());
	});
	Request->ProcessRequest();
}

void FMatchSearch::HandleAnswer(int32 Code, const FString& Content)
{
	const bool bSentTicket = Ticket && !Ticket->GetHex().IsEmpty();
	Ticket.Reset(); // Only for the first question.

	FString NewId;
	FMatchInfo Match;
	const ESearchStatus NewStatus = Code == 200 ? Parse(Content, NewId, Match) : ESearchStatus::Invalid;
	if (NewStatus != ESearchStatus::Invalid)
	{
		if (NewStatus != Status || Id.IsEmpty())
		{
			UE_LOG(LogSweepSnipeMatchSearch, Log, TEXT("Search status %d after %.0f s"), int32(NewStatus), GetSeconds());
		}
		Id = NewId;
		Status = NewStatus;
		Misses = 0;
	}
	switch (NewStatus)
	{
	case ESearchStatus::Ready:
		Finish(FText::GetEmpty(), Match);
		return;
	case ESearchStatus::Failed:
		Finish(LOCTEXT("StartFailed", "There was an opponent, but the match's server couldn't start. Try again."));
		return;
	case ESearchStatus::Invalid:
		break;
	default:
		AskAgain();
		return;
	}

	UE_LOG(LogSweepSnipeMatchSearch, Log, TEXT("Answer %d"), Code);
	if (Id.IsEmpty())
	{
		Finish(ErrorFor(Code, bSentTicket));
	}
	else if (Code == 404 && ++Restarts <= MaxRestarts) // The service has restarted, or hadn't heard from us for too long.
	{
		Begin();
	}
	else if (Code != 404 && ++Misses < MaxMisses)
	{
		AskAgain();
	}
	else
	{
		Finish(ErrorFor(Code, false));
	}
}

void FMatchSearch::AskAgain()
{
	// Reset, which the destructor calls too, removes this.
	WaitHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this](float)
	{
		WaitHandle.Reset();
		Send(TEXT("GET"), TEXT("/search/") + Id);
		return false;
	}), float(AskSeconds));
}

ESearchStatus FMatchSearch::Parse(const FString& Json, FString& OutId, FMatchInfo& OutMatch)
{
	constexpr int32 MaxIdLength = 64;
	TSharedPtr<FJsonObject> Object;
	FString Name;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Object) || !Object.IsValid()
		|| !Object->TryGetStringField(TEXT("id"), OutId) || !Object->TryGetStringField(TEXT("status"), Name))
	{
		return ESearchStatus::Invalid;
	}
	// It goes into URLs.
	if (OutId.IsEmpty() || OutId.Len() > MaxIdLength || Algo::AnyOf(OutId, [](TCHAR Char) { return !FChar::IsHexDigit(Char); }))
	{
		return ESearchStatus::Invalid;
	}
	if (Name == TEXT("ready"))
	{
		OutMatch.bMatchmade = true;
		return FMatchService::ParseMatch(Json, OutMatch) == EMatchStatus::Ready ? ESearchStatus::Ready : ESearchStatus::Invalid;
	}
	return Name == TEXT("searching") ? ESearchStatus::Searching
		: Name == TEXT("starting") ? ESearchStatus::Starting
		: Name == TEXT("full") ? ESearchStatus::Full
		: Name == TEXT("failed") ? ESearchStatus::Failed
		: ESearchStatus::Invalid;
}

#undef LOCTEXT_NAMESPACE

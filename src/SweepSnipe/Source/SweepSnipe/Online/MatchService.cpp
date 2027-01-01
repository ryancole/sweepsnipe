// Copyright Epic Games, Inc. All Rights Reserved.

#include "Online/MatchService.h"
#include "Dom/JsonObject.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Online/JoinCode.h"
#include "Online/SteamTicket.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Settings/SweepSnipeSettings.h"

#define LOCTEXT_NAMESPACE "SweepSnipeMatchService"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeMatchService, Log, All);

namespace
{
	/** The service may answer only once the server has started, within 60 s. */
	constexpr float TimeoutSeconds = 90.f;
	/** The service gives Steam 10 s to answer. */
	constexpr float PassTimeoutSeconds = 20.f;
	constexpr float AskAgainSeconds = 2.f;
	/** Longer than the service gives a server to start, after which it says it failed. */
	constexpr double StartSeconds = 330.0;
	/** While a server starts, a few lost answers don't matter. */
	constexpr int32 MaxMisses = 5;
	constexpr double TicketSeconds = 10.0;
	/** The service's name for Steam tickets: SteamAuth.Identity in src/MatchService. */
	const char* TicketService = "sweepsnipe-match-service";

	FText ErrorFor(int32 Status, bool bSentTicket)
	{
		switch (Status)
		{
		case 0: return LOCTEXT("Unreachable", "The match service isn't answering.");
		case 401: return bSentTicket ? LOCTEXT("BadTicket", "Steam couldn't confirm who you are. Restart Steam and the game, then try again.")
			: LOCTEXT("NeedsSteam", "You need to be signed in to Steam to play. Sign in, then restart the game.");
		case 403: return LOCTEXT("NotAllowed", "Your Steam account can't start matches yet. You can still join them.");
		case 404: return LOCTEXT("NoSuchMatch", "There's no match with that code. It may have ended.");
		case 409: return LOCTEXT("AlreadyHosting", "Your last match still has someone in it. You can start another once it's empty.");
		case 429: return LOCTEXT("TooMany", "Too many tries. Wait a while, then try again.");
		case 502: return LOCTEXT("SteamDown", "Steam isn't answering. Try again in a few minutes.");
		case 503: return LOCTEXT("Full", "Every server is taken. Try again in a few minutes.");
		default: return LOCTEXT("Failed", "The match service couldn't start a match.");
		}
	}
}

FString FMatchService::GetUrl()
{
	FString Url = WITH_EDITOR ? USweepSnipeSettings::Get().EditorMatchServiceUrl : USweepSnipeSettings::Get().MatchServiceUrl;
	FParse::Value(FCommandLine::Get(), TEXT("MatchService="), Url);
	Url.RemoveFromEnd(TEXT("/"));
	return Url;
}

TSharedPtr<FSteamTicket> FMatchService::RequestTicket()
{
	return IsPrivate(GetUrl()) ? FSteamTicket::Request(TicketService) : nullptr;
}

FMatchService::~FMatchService()
{
	Cancel();
}

void FMatchService::Create(const FSoftObjectPath& Map, FOnMatch InOnDone)
{
	Cancel();
	bCreating = true;
	OnDone = MoveTemp(InOnDone);
	FString Body;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Body);
	Writer->WriteObjectStart();
	Writer->WriteValue(TEXT("map"), Map.GetAssetName());
	Writer->WriteObjectEnd();
	Writer->Close();

	SendWithTicket(TEXT("/matches"), Body);
}

void FMatchService::GetPass(const FMatchInfo& Match, FOnMatch InOnDone)
{
	Cancel();
	OnDone = MoveTemp(InOnDone);
	PassMatch = Match;
	PassMatch->Pass.Reset();
	PassMatch->TrafficKey.Reset();
	if (Match.Code.IsEmpty())
	{
		Finish(FText::GetEmpty(), Match);
		return;
	}
	SendWithTicket(TEXT("/matches/") + Match.Code + TEXT("/pass"), FString());
}

void FMatchService::SendWithTicket(const FString& Path, const FString& Body)
{
	Ticket = RequestTicket();
	if (!Ticket)
	{
		Send(TEXT("POST"), Path, Body);
		return;
	}
	// Reset, which the destructor calls too, removes this.
	WaitHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this, Path, Body, Deadline = FPlatformTime::Seconds() + TicketSeconds](float)
	{
		if (!Ticket->IsDone() && FPlatformTime::Seconds() < Deadline)
		{
			return true;
		}
		WaitHandle.Reset();
		Send(TEXT("POST"), Path, Body);
		return false;
	}));
}

void FMatchService::Find(const FString& Code, FOnMatch InOnDone)
{
	Cancel();
	OnDone = MoveTemp(InOnDone);
	Send(TEXT("GET"), TEXT("/matches/") + Code);
}

void FMatchService::Cancel()
{
	// Otherwise its server would run for minutes, and count as the one match this player may have. If the service hasn't
	// told us the code yet, it notices by itself that we stop listening.
	if (bCreating && !StartingCode.IsEmpty())
	{
		const FString Url = GetUrl() + TEXT("/matches/") + StartingCode;
		UE_LOG(LogSweepSnipeMatchService, Log, TEXT("DELETE %s"), *Url);
		const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Delete = FHttpModule::Get().CreateRequest();
		Delete->SetVerb(TEXT("DELETE"));
		Delete->SetURL(Url);
		Delete->ProcessRequest(); // Whatever the answer.
	}
	Reset();
}

void FMatchService::Reset()
{
	bCreating = false;
	PassMatch.Reset();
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
	StartingCode.Reset();
	Misses = 0;
}

void FMatchService::Finish(const FText& Error, const FMatchInfo& Match)
{
	const FOnMatch Done = MoveTemp(OnDone); // Outlives the request, and lets it start another.
	Reset();
	Done(Error, Match);
}

void FMatchService::Send(const TCHAR* Verb, const FString& Path, const FString& Body)
{
	const FString Url = GetUrl() + Path;
	UE_LOG(LogSweepSnipeMatchService, Log, TEXT("%s %s %s"), Verb, *Url, *Body);
	Request = FHttpModule::Get().CreateRequest().ToSharedPtr();
	Request->SetVerb(Verb);
	Request->SetURL(Url);
	const float Timeout = PassMatch ? PassTimeoutSeconds : TimeoutSeconds;
	Request->SetTimeout(Timeout);
	Request->SetActivityTimeout(Timeout); // It may say nothing while the server starts.
	if (!Body.IsEmpty())
	{
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		Request->SetContentAsString(Body);
	}
	if (Ticket && !Ticket->GetHex().IsEmpty())
	{
		Request->SetHeader(TEXT("Authorization"), TEXT("Steam ") + Ticket->GetHex());
	}
	// Reset, which the destructor calls too, unbinds this.
	Request->OnProcessRequestComplete().BindLambda([this](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
	{
		Request.Reset();
		const int32 Status = bConnected && Response.IsValid() ? Response->GetResponseCode() : 0;
		const FString Content = Status ? Response->GetContentAsString() : FString();
		UE_LOG(LogSweepSnipeMatchService, Log, TEXT("Answer %d: %s"), Status, !Status ? TEXT("none") : PassMatch ? TEXT("(about a pass)") : *Content.Left(300));
		HandleAnswer(Status, Content);
	});
	Request->ProcessRequest();
}

void FMatchService::HandleAnswer(int32 Status, const FString& Content)
{
	const bool bSentTicket = Ticket && !Ticket->GetHex().IsEmpty();
	if (PassMatch)
	{
		FMatchInfo Match = *PassMatch;
		if (Status == 204 || (Status == 200 && ParsePass(Content, Match)))
		{
			Finish(FText::GetEmpty(), Match);
		}
		else
		{
			Finish((Status >= 200 && Status < 300) || Status == 500 ? LOCTEXT("NoPass", "The match service couldn't confirm who you are. Try again.") : ErrorFor(Status, bSentTicket));
		}
		return;
	}
	Ticket.Reset(); // Only for the first question.
	const FText StartFailed = LOCTEXT("StartFailed", "The match's server couldn't start. Try again.");

	FMatchInfo Match;
	switch (Status >= 200 && Status < 300 ? ParseMatch(Content, Match) : EMatchStatus::Invalid)
	{
	case EMatchStatus::Ready:
		Finish(FText::GetEmpty(), Match);
		return;
	case EMatchStatus::Failed:
		Finish(StartFailed);
		return;
	case EMatchStatus::Starting:
		if (StartingCode.IsEmpty())
		{
			StartingCode = Match.Code;
			StartDeadline = FPlatformTime::Seconds() + StartSeconds;
		}
		Misses = 0;
		AskAgain();
		return;
	default:
		break;
	}
	if (StartingCode.IsEmpty())
	{
		Finish(ErrorFor(Status, bSentTicket));
	}
	else if (Status == 404) // It was there, so it has ended.
	{
		Finish(StartFailed);
	}
	else if (++Misses < MaxMisses)
	{
		AskAgain();
	}
	else
	{
		Finish(ErrorFor(Status, false));
	}
}

void FMatchService::AskAgain()
{
	if (FPlatformTime::Seconds() >= StartDeadline)
	{
		Finish(LOCTEXT("StartTimeout", "The match's server is taking too long to start. Try again."));
		return;
	}
	// Reset, which the destructor calls too, removes this.
	WaitHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this](float)
	{
		WaitHandle.Reset();
		Send(TEXT("GET"), TEXT("/matches/") + StartingCode);
		return false;
	}), AskAgainSeconds);
}

EMatchStatus FMatchService::ParseMatch(const FString& Json, FMatchInfo& OutMatch)
{
	TSharedPtr<FJsonObject> Object;
	FString Code;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Object) || !Object.IsValid()
		|| !Object->TryGetStringField(TEXT("code"), Code) || !SweepSnipe::JoinCode::Normalize(Code, OutMatch.Code))
	{
		return EMatchStatus::Invalid;
	}
	FString Status;
	Object->TryGetStringField(TEXT("status"), Status);
	if (Status == TEXT("starting"))
	{
		return EMatchStatus::Starting;
	}
	if (Status == TEXT("failed"))
	{
		return EMatchStatus::Failed;
	}
	FString Address;
	return (Status.IsEmpty() || Status == TEXT("ready")) && Object->TryGetStringField(TEXT("address"), Address)
		&& USweepSnipeTravelSubsystem::NormalizeAddress(Address, OutMatch.Address) ? EMatchStatus::Ready : EMatchStatus::Invalid;
}

bool FMatchService::ParsePass(const FString& Json, FMatchInfo& OutMatch)
{
	constexpr int32 MaxLength = 100;
	constexpr int32 KeyLength = 64;
	TSharedPtr<FJsonObject> Object;
	FString Pass;
	FString Key;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Object) || !Object.IsValid()
		|| !Object->TryGetStringField(TEXT("pass"), Pass) || Pass.Len() > MaxLength || GetPassOwner(Pass).IsEmpty()
		|| !Object->TryGetStringField(TEXT("key"), Key) || Key.Len() != KeyLength)
	{
		return false;
	}
	for (const TCHAR Char : Pass)
	{
		if (!FChar::IsAlnum(Char) && Char != TEXT('-'))
		{
			return false;
		}
	}
	for (const TCHAR Char : Key)
	{
		if (!FChar::IsHexDigit(Char))
		{
			return false;
		}
	}
	OutMatch.Pass = Pass;
	OutMatch.TrafficKey = Key;
	return true;
}

FString FMatchService::GetPassOwner(const FString& Pass)
{
	FString Owner;
	FString Signature;
	return Pass.Split(TEXT("-"), &Owner, &Signature) ? Owner : FString();
}

bool FMatchService::IsPrivate(const FString& Url)
{
	if (Url.StartsWith(TEXT("https://")))
	{
		return true;
	}
	const FString Host = FGenericPlatformHttp::GetUrlDomain(Url);
	return Host == TEXT("127.0.0.1") || Host == TEXT("localhost");
}

#undef LOCTEXT_NAMESPACE

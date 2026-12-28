// Copyright Epic Games, Inc. All Rights Reserved.

#include "Online/StatsService.h"
#include "Dom/JsonObject.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Online/MatchService.h"
#include "Online/SteamTicket.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#define LOCTEXT_NAMESPACE "SweepSnipeStats"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeStats, Log, All);

namespace
{
	/** Long enough for the service to ask Steam and try the database. */
	constexpr float TimeoutSeconds = 40.f;
	constexpr double TicketSeconds = 10.0;

	FText ErrorFor(int32 Status, bool bSentTicket)
	{
		switch (Status)
		{
		case 0: return LOCTEXT("Unreachable", "The match service isn't answering.");
		case 401: return bSentTicket ? LOCTEXT("BadTicket", "Steam couldn't confirm who you are. Restart Steam and the game, then try again.")
			: LOCTEXT("NeedsSteam", "You need to be signed in to Steam to see your stats. Sign in, then restart the game.");
		case 404: return LOCTEXT("NotKept", "Stats aren't being recorded yet.");
		case 429: return LOCTEXT("TooMany", "Too many tries. Wait a while, then try again.");
		case 502: return LOCTEXT("SteamDown", "Steam isn't answering. Try again in a few minutes.");
		default: return LOCTEXT("Failed", "Your stats aren't available right now. Try again in a few minutes.");
		}
	}
}

FStatsService::~FStatsService()
{
	Cancel();
}

void FStatsService::Get(FOnStats InOnDone)
{
	Cancel();
	OnDone = MoveTemp(InOnDone);
	GiveUpTime = FPlatformTime::Seconds() + GiveUpSeconds;
	Ask();
}

void FStatsService::Cancel()
{
	Reset();
}

void FStatsService::Reset()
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
}

void FStatsService::Finish(const FText& Error, const FPlayerStats& Stats)
{
	const FOnStats Done = MoveTemp(OnDone); // Outlives the request, and lets it start another.
	Reset();
	Done(Error, Stats);
}

void FStatsService::Ask()
{
	Ticket = FMatchService::RequestTicket();
	if (!Ticket)
	{
		Send();
		return;
	}
	// Reset, which the destructor calls too, removes this.
	WaitHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this, Deadline = FPlatformTime::Seconds() + TicketSeconds](float)
	{
		if (!Ticket->IsDone() && FPlatformTime::Seconds() < Deadline)
		{
			return true;
		}
		WaitHandle.Reset();
		Send();
		return false;
	}));
}

void FStatsService::Send()
{
	Request = FHttpModule::Get().CreateRequest().ToSharedPtr();
	Request->SetVerb(TEXT("GET"));
	Request->SetURL(FMatchService::GetUrl() + TEXT("/stats"));
	Request->SetTimeout(TimeoutSeconds);
	Request->SetActivityTimeout(TimeoutSeconds);
	if (Ticket && !Ticket->GetHex().IsEmpty())
	{
		Request->SetHeader(TEXT("Authorization"), TEXT("Steam ") + Ticket->GetHex());
	}
	// Reset, which the destructor calls too, unbinds this.
	Request->OnProcessRequestComplete().BindLambda([this](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
	{
		Request.Reset();
		const int32 Status = bConnected && Response.IsValid() ? Response->GetResponseCode() : 0;
		UE_LOG(LogSweepSnipeStats, Log, TEXT("Answer %d"), Status);
		HandleAnswer(Status, Status ? Response->GetContentAsString() : FString());
	});
	Request->ProcessRequest();
}

void FStatsService::HandleAnswer(int32 Status, const FString& Content)
{
	const bool bSentTicket = Ticket && !Ticket->GetHex().IsEmpty();
	FPlayerStats Stats;
	if (Status == 200 && Parse(Content, Stats))
	{
		Finish(FText::GetEmpty(), Stats);
	}
	else if (Status == 503 && FPlatformTime::Seconds() + RetrySeconds < GiveUpTime)
	{
		// Reset, which the destructor calls too, removes this.
		WaitHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this](float)
		{
			WaitHandle.Reset();
			Ask();
			return false;
		}), float(RetrySeconds));
	}
	else
	{
		Finish(ErrorFor(Status, bSentTicket));
	}
}

bool FStatsService::Parse(const FString& Json, FPlayerStats& OutStats)
{
	TSharedPtr<FJsonObject> Object;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Object) || !Object.IsValid())
	{
		return false;
	}
	const TPair<const TCHAR*, int64*> Fields[] = {
		{ TEXT("matches"), &OutStats.Matches }, { TEXT("wins"), &OutStats.Wins }, { TEXT("seconds"), &OutStats.Seconds }, { TEXT("kills"), &OutStats.Kills },
		{ TEXT("deaths"), &OutStats.Deaths }, { TEXT("rifleKills"), &OutStats.RifleKills }, { TEXT("headshotKills"), &OutStats.HeadshotKills },
		{ TEXT("grenadeKills"), &OutStats.GrenadeKills }, { TEXT("rocketKills"), &OutStats.RocketKills }, { TEXT("meleeKills"), &OutStats.MeleeKills },
		{ TEXT("shotsFired"), &OutStats.ShotsFired }, { TEXT("shotsHit"), &OutStats.ShotsHit }, { TEXT("rating"), &OutStats.Rating },
	};
	for (const TPair<const TCHAR*, int64*>& Field : Fields)
	{
		if (!Object->TryGetNumberField(Field.Key, *Field.Value))
		{
			return false;
		}
	}
	return true;
}

#undef LOCTEXT_NAMESPACE

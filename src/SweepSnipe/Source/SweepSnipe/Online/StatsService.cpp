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

	const TCHAR* ReplaysPath = TEXT("/replays/");
	const TCHAR* ClipsPath = TEXT("/clips");

	FText ErrorFor(int32 Status, bool bSentTicket, const FString& Path)
	{
		if (Status == 404 && Path.StartsWith(ReplaysPath))
		{
			return LOCTEXT("NoReplay", "This replay isn't kept any more.");
		}
		if (Path.StartsWith(ClipsPath) && (Status == 404 || Status == 409))
		{
			return Status == 409 ? LOCTEXT("ManyClips", "You have 50 clips, which is the most there can be. Delete one first.")
				: LOCTEXT("NoClips", "Clips of this can't be kept.");
		}
		switch (Status)
		{
		case 0: return LOCTEXT("Unreachable", "The match service isn't answering.");
		case 401: return bSentTicket ? LOCTEXT("BadTicket", "Steam couldn't confirm who you are. Restart Steam and the game, then try again.")
			: LOCTEXT("NeedsSteam", "You need to be signed in to Steam to see this. Sign in, then restart the game.");
		case 404: return LOCTEXT("NotKept", "Stats aren't being recorded yet.");
		case 429: return LOCTEXT("TooMany", "Too many tries. Wait a while, then try again.");
		case 502: return LOCTEXT("SteamDown", "Steam isn't answering. Try again in a few minutes.");
		default: return LOCTEXT("Failed", "This isn't available right now. Try again in a few minutes.");
		}
	}
}

FStatsService::~FStatsService()
{
	Cancel();
}

template <typename T>
void FStatsService::Start(const FString& InPath, TFunction<void(const FText& Error, const T& Answer)> InOnDone, const TCHAR* InVerb, const FString& InBody)
{
	Cancel();
	Path = InPath;
	Verb = InVerb;
	Body = InBody;
	const TSharedRef<T> Answer = MakeShared<T>();
	Read = [Answer](const FString& Json) { return Parse(Json, *Answer); };
	OnDone = [Answer, InOnDone = MoveTemp(InOnDone)](const FText& Error) { InOnDone(Error, Error.IsEmpty() ? *Answer : T()); };
	GiveUpTime = FPlatformTime::Seconds() + GiveUpSeconds;
	Ask();
}

void FStatsService::Get(FOnStats InOnDone)
{
	Start<FPlayerStats>(TEXT("/stats"), MoveTemp(InOnDone));
}

void FStatsService::GetLeaderboard(FOnLeaderboard InOnDone)
{
	Start<FLeaderboard>(TEXT("/leaderboard"), MoveTemp(InOnDone));
}

void FStatsService::GetDots(FOnDots InOnDone)
{
	Start<FGlobeDots>(TEXT("/regions"), MoveTemp(InOnDone));
}

void FStatsService::GetHistory(FOnHistory InOnDone)
{
	Start<FMatchHistory>(TEXT("/history"), MoveTemp(InOnDone));
}

void FStatsService::GetReplayLink(const FGuid& Match, FOnLink InOnDone)
{
	Start<FString>(ReplaysPath + Match.ToString(EGuidFormats::DigitsWithHyphensLower), MoveTemp(InOnDone));
}

void FStatsService::GetClips(FOnClips InOnDone)
{
	Start<FSavedClips>(ClipsPath, MoveTemp(InOnDone));
}

void FStatsService::SaveClip(const SweepSnipe::Replay::FClip& Clip, FOnClips InOnDone)
{
	Start<FSavedClips>(ClipsPath, MoveTemp(InOnDone), TEXT("POST"), MakeBody(Clip));
}

void FStatsService::DeleteClip(const FGuid& Clip, FOnClips InOnDone)
{
	Start<FSavedClips>(ClipsPath / Clip.ToString(EGuidFormats::DigitsWithHyphensLower), MoveTemp(InOnDone), TEXT("DELETE"));
}

void FStatsService::Cancel()
{
	Reset();
}

void FStatsService::Reset()
{
	OnDone.Reset();
	Read.Reset();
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

void FStatsService::Finish(const FText& Error)
{
	const TFunction<void(const FText&)> Done = MoveTemp(OnDone); // Outlives the request, and lets it start another.
	Reset();
	Done(Error);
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
	Request->SetVerb(Verb);
	if (!Body.IsEmpty())
	{
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		Request->SetContentAsString(Body);
	}
	Request->SetURL(FMatchService::GetUrl() + Path);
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
	if (Status == 200 && Read(Content))
	{
		Finish(FText::GetEmpty());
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
		Finish(ErrorFor(Status, bSentTicket, Path));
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

bool FStatsService::Parse(const FString& Json, FLeaderboard& OutLeaderboard)
{
	OutLeaderboard = FLeaderboard();
	TSharedPtr<FJsonObject> Object;
	const TArray<TSharedPtr<FJsonValue>>* Top = nullptr;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Object) || !Object.IsValid()
		|| !Object->TryGetNumberField(TEXT("players"), OutLeaderboard.Players) || !Object->TryGetArrayField(TEXT("top"), Top))
	{
		return false;
	}
	FLeaderboard::FOwn Own;
	if (Object->TryGetNumberField(TEXT("place"), Own.Place) && Object->TryGetNumberField(TEXT("rating"), Own.Rating))
	{
		OutLeaderboard.Own = Own;
	}
	for (const TSharedPtr<FJsonValue>& Value : *Top)
	{
		const TSharedPtr<FJsonObject>* Row = nullptr;
		FLeaderboardEntry& Entry = OutLeaderboard.Top.AddDefaulted_GetRef();
		if (!Value->TryGetObject(Row) || !(*Row)->TryGetNumberField(TEXT("place"), Entry.Place) || !(*Row)->TryGetNumberField(TEXT("rating"), Entry.Rating)
			|| !(*Row)->TryGetBoolField(TEXT("you"), Entry.bYou))
		{
			return false;
		}
		(*Row)->TryGetStringField(TEXT("name"), Entry.Name);
	}
	return true;
}

bool FStatsService::Parse(const FString& Json, FGlobeDots& OutDots)
{
	OutDots = FGlobeDots();
	TSharedPtr<FJsonObject> Object;
	const TArray<TSharedPtr<FJsonValue>>* Dots = nullptr;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Object) || !Object.IsValid() || !Object->TryGetArrayField(TEXT("dots"), Dots))
	{
		return false;
	}
	for (const TSharedPtr<FJsonValue>& Value : *Dots)
	{
		const TSharedPtr<FJsonObject>* Row = nullptr;
		FGlobeDot& Dot = OutDots.Dots.AddDefaulted_GetRef();
		if (!Value->TryGetObject(Row) || !(*Row)->TryGetNumberField(TEXT("latitude"), Dot.Latitude) || !(*Row)->TryGetNumberField(TEXT("longitude"), Dot.Longitude)
			|| !(*Row)->TryGetNumberField(TEXT("weight"), Dot.Weight))
		{
			return false;
		}
	}
	return true;
}

bool FStatsService::Parse(const FString& Json, FMatchHistory& OutHistory)
{
	OutHistory = FMatchHistory();
	TSharedPtr<FJsonObject> Object;
	const TArray<TSharedPtr<FJsonValue>>* Matches = nullptr;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Object) || !Object.IsValid() || !Object->TryGetArrayField(TEXT("matches"), Matches))
	{
		return false;
	}
	for (const TSharedPtr<FJsonValue>& Value : *Matches)
	{
		const TSharedPtr<FJsonObject>* Row = nullptr;
		FString Id, EndedAt, EndedBy;
		FPastMatch& Match = OutHistory.Matches.AddDefaulted_GetRef();
		if (!Value->TryGetObject(Row) || !(*Row)->TryGetStringField(TEXT("id"), Id) || !FGuid::Parse(Id, Match.Id) || !(*Row)->TryGetStringField(TEXT("endedAt"), EndedAt)
			|| !FDateTime::ParseIso8601(*EndedAt, Match.EndedAt) || !(*Row)->TryGetStringField(TEXT("endedBy"), EndedBy) || !(*Row)->TryGetStringField(TEXT("map"), Match.Map)
			|| !(*Row)->TryGetBoolField(TEXT("won"), Match.bWon) || !(*Row)->TryGetNumberField(TEXT("kills"), Match.Kills)
			|| !(*Row)->TryGetNumberField(TEXT("opponentKills"), Match.OpponentKills))
		{
			return false;
		}
		Match.bLeft = EndedBy == TEXT("leaving");
		(*Row)->TryGetStringField(TEXT("opponent"), Match.Opponent);
		(*Row)->TryGetNumberField(TEXT("replay"), Match.ReplayVersion);
		(*Row)->TryGetNumberField(TEXT("slot"), Match.Slot);
		Match.TeamKills = Match.Kills;
		(*Row)->TryGetNumberField(TEXT("teamKills"), Match.TeamKills); // This and the next only come for matches with teammates.
		(*Row)->TryGetNumberField(TEXT("teamSize"), Match.TeamSize);
		(*Row)->TryGetNumberField(TEXT("opponents"), Match.Opponents);
		if (int32 Change = 0; (*Row)->TryGetNumberField(TEXT("ratingChange"), Change))
		{
			Match.RatingChange = Change;
		}
	}
	return true;
}

FString FStatsService::MakeBody(const SweepSnipe::Replay::FClip& Clip)
{
	return FString::Printf(TEXT("{\"id\":\"%s\",\"match\":\"%s\",\"start\":%d,\"end\":%d,\"camera\":\"%s\"%s}"), *Clip.Id.ToString(EGuidFormats::DigitsWithHyphensLower),
		*Clip.Match.ToString(EGuidFormats::DigitsWithHyphensLower), FMath::RoundToInt(Clip.Start * 1000.f), FMath::RoundToInt(Clip.End * 1000.f), *Clip.CameraToText(),
		Clip.Label.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(",\"label\":\"%s\""), *Clip.Label));
}

bool FStatsService::Parse(const FString& Json, FSavedClips& OutClips)
{
	OutClips = FSavedClips();
	TSharedPtr<FJsonObject> Object;
	const TArray<TSharedPtr<FJsonValue>>* Clips = nullptr;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Object) || !Object.IsValid() || !Object->TryGetArrayField(TEXT("clips"), Clips))
	{
		return false;
	}
	for (const TSharedPtr<FJsonValue>& Value : *Clips)
	{
		const TSharedPtr<FJsonObject>* Row = nullptr;
		FString Id, Match, Camera, CreatedAt;
		int32 Start = 0, End = 0;
		FSavedClip& Saved = OutClips.Clips.AddDefaulted_GetRef();
		if (!Value->TryGetObject(Row) || !(*Row)->TryGetStringField(TEXT("id"), Id) || !FGuid::Parse(Id, Saved.Clip.Id) || !(*Row)->TryGetStringField(TEXT("match"), Match)
			|| !FGuid::Parse(Match, Saved.Clip.Match) || !(*Row)->TryGetNumberField(TEXT("start"), Start) || !(*Row)->TryGetNumberField(TEXT("end"), End)
			|| !(*Row)->TryGetStringField(TEXT("camera"), Camera) || !Saved.Clip.CameraFromText(Camera) || !(*Row)->TryGetStringField(TEXT("map"), Saved.Map)
			|| !(*Row)->TryGetNumberField(TEXT("replay"), Saved.ReplayVersion) || !(*Row)->TryGetStringField(TEXT("createdAt"), CreatedAt)
			|| !FDateTime::ParseIso8601(*CreatedAt, Saved.CreatedAt))
		{
			return false;
		}
		Saved.Clip.Start = Start / 1000.f;
		Saved.Clip.End = End / 1000.f;
		(*Row)->TryGetStringField(TEXT("label"), Saved.Clip.Label);
	}
	return true;
}

bool FStatsService::Parse(const FString& Json, FString& OutLink)
{
	TSharedPtr<FJsonObject> Object;
	return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Object) && Object.IsValid() && Object->TryGetStringField(TEXT("url"), OutLink)
		&& (OutLink.StartsWith(TEXT("https://")) || OutLink.StartsWith(TEXT("http://")));
}

#undef LOCTEXT_NAMESPACE

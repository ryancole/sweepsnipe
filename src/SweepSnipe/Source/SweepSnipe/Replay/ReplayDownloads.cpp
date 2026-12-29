// Copyright Epic Games, Inc. All Rights Reserved.

#include "Replay/ReplayDownloads.h"
#include "Engine/Engine.h"
#include "Engine/PendingNetGame.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Replay/SweepSnipeReplayController.h"

#define LOCTEXT_NAMESPACE "SweepSnipeReplayDownloads"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeDownloads, Log, All);

namespace
{
	constexpr float TimeoutSeconds = 60.f;
	/** The service deletes them too, so the player's machine shouldn't keep them for good. */
	constexpr double KeepDays = 7.0;
	const TCHAR* Prefix = TEXT("Past-");
	const TCHAR* Extension = TEXT(".replay");

	/** Where the engine looks for them. */
	FString Folder()
	{
		return FPaths::ProjectSavedDir() / TEXT("Demos");
	}
}

FString UReplayDownloads::GetName(const FGuid& Match)
{
	return Prefix + Match.ToString(EGuidFormats::DigitsLower);
}

FString UReplayDownloads::GetFile(const FGuid& Match)
{
	return Folder() / GetName(Match) + Extension;
}

void UReplayDownloads::Deinitialize()
{
	Cancel();
	ClipService.Cancel();
	Super::Deinitialize();
}

void UReplayDownloads::Cancel()
{
	OnDone.Reset();
	Service.Cancel();
	FTSTicker::RemoveTicker(PlayHandle);
	PlayHandle.Reset();
	if (Request)
	{
		Request->OnProcessRequestComplete().Unbind();
		Request->CancelRequest();
		Request.Reset();
	}
}

bool UReplayDownloads::TakeReturning()
{
	const bool bWas = bReturning;
	bReturning = false;
	bWatching = false; // There's a menu.
	return bWas;
}

void UReplayDownloads::Open(const FGuid& Match, int32 InOwnSlot, FOnOpened InOnDone)
{
	Cancel();
	Wanted = Match;
	OwnSlot = InOwnSlot;
	Clip.Reset();
	Begin(MoveTemp(InOnDone));
}

void UReplayDownloads::Open(const SweepSnipe::Replay::FClip& InClip, FOnOpened InOnDone)
{
	Cancel();
	Wanted = InClip.Match;
	OwnSlot = INDEX_NONE;
	Clip = InClip;
	Begin(MoveTemp(InOnDone));
}

void UReplayDownloads::SaveClip(const SweepSnipe::Replay::FClip& NewClip, FOnOpened OnSaved)
{
	ClipService.SaveClip(NewClip, [OnSaved = MoveTemp(OnSaved)](const FText& Error, const FSavedClips&) { OnSaved(Error); });
}

void UReplayDownloads::Begin(FOnOpened InOnDone)
{
	const FGuid Match = Wanted;
	OnDone = MoveTemp(InOnDone);
	DeleteOld();
	if (IFileManager::Get().FileSize(*GetFile(Match)) > 0)
	{
		Play();
		return;
	}
	Service.GetReplayLink(Match, [this](const FText& Error, const FString& Link)
	{
		if (Error.IsEmpty())
		{
			Download(Link);
		}
		else
		{
			Finish(Error);
		}
	});
}

void UReplayDownloads::Download(const FString& Link)
{
	Request = FHttpModule::Get().CreateRequest().ToSharedPtr();
	Request->SetVerb(TEXT("GET"));
	Request->SetURL(Link); // Never logged: whoever has it can read the file.
	Request->SetTimeout(TimeoutSeconds);
	Request->SetActivityTimeout(TimeoutSeconds);
	// Cancel, which is called before this goes, unbinds this.
	Request->OnProcessRequestComplete().BindLambda([this](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
	{
		Request.Reset();
		const int32 Status = bConnected && Response.IsValid() ? Response->GetResponseCode() : 0;
		UE_LOG(LogSweepSnipeDownloads, Log, TEXT("Answer %d, %d bytes"), Status, Status ? Response->GetContent().Num() : 0);
		if (Status == 404)
		{
			Finish(LOCTEXT("Gone", "This replay isn't kept any more."));
		}
		else if (Status != 200 || Response->GetContent().IsEmpty())
		{
			Finish(LOCTEXT("NoDownload", "Downloading the replay failed. Try again."));
		}
		else if (!Save(GetFile(Wanted), Response->GetContent()))
		{
			Finish(LOCTEXT("NoSave", "Saving the replay failed. Is the disk full?"));
		}
		else
		{
			Play();
		}
	});
	Request->ProcessRequest();
}

bool UReplayDownloads::Save(const FString& File, TConstArrayView<uint8> Bytes)
{
	const FString Part = File + TEXT(".part");
	if (FFileHelper::SaveArrayToFile(Bytes, *Part) && IFileManager::Get().Move(*File, *Part))
	{
		return true;
	}
	IFileManager::Get().Delete(*Part, false, false, true);
	return false;
}

void UReplayDownloads::Play()
{
	// Between frames, as it loads the level there and then.
	PlayHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
	{
		PlayHandle.Reset();
		ASweepSnipeReplayController::Play(*GetGameInstance(), GetName(Wanted));
		WatchStart();
		return false;
	}));
}

void UReplayDownloads::WatchStart()
{
	// It loads the level some frames later, and that ends the menu's world. Until then it has a driver for the replay, which goes to a
	// pending game before the level loads. If it can't read the file, the driver stays, but has stopped.
	PlayHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this, Menu = TWeakObjectPtr<const UWorld>(GetWorld())](float)
	{
		const UWorld* World = GetWorld();
		const FWorldContext* Context = GetGameInstance()->GetWorldContext();
		if (World && World == Menu.Get() && (World->IsPlayingReplay() || (Context && Context->PendingNetGame)))
		{
			return true;
		}
		PlayHandle.Reset();
		bWatching = World && World != Menu.Get();
		if (!bWatching)
		{
			UE_LOG(LogSweepSnipeDownloads, Warning, TEXT("The engine can't play %s"), *GetName(Wanted));
			IFileManager::Get().Delete(*GetFile(Wanted), false, false, true); // To download it anew.
		}
		Finish(bWatching ? FText::GetEmpty() : LOCTEXT("NoPlay", "The replay can't be played. Try again."));
		return false;
	}));
}

void UReplayDownloads::Finish(const FText& Error)
{
	if (const FOnOpened Done = MoveTemp(OnDone)) // Outlives what it may start.
	{
		OnDone.Reset();
		Done(Error);
	}
}

void UReplayDownloads::DeleteOld() const
{
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Folder() / Prefix + TEXT("*")), true, false);
	for (const FString& File : Files)
	{
		const FString Path = Folder() / File;
		if (IFileManager::Get().GetFileAgeSeconds(*Path) > KeepDays * 24.0 * 60.0 * 60.0)
		{
			IFileManager::Get().Delete(*Path, false, false, true);
		}
	}
}

#undef LOCTEXT_NAMESPACE

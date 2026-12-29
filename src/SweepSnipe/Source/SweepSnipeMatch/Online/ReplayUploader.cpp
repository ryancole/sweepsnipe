// Copyright Epic Games, Inc. All Rights Reserved.

#include "Online/ReplayUploader.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "LocalFileNetworkReplayStreaming.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Replay/MatchReplay.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeReplays, Log, All);

namespace
{
	/** Long enough for the service to try the database, or for a file of the largest size over a poor connection. */
	constexpr float TimeoutSeconds = 60.f;

	/** What became of a replay. Also straight to the output, as Shipping builds don't log. */
	void Say(const FString& What)
	{
		UE_LOG(LogSweepSnipeReplays, Log, TEXT("%s"), *What);
#if UE_BUILD_SHIPPING
		printf("SWEEPSNIPE REPLAY %s\n", TCHAR_TO_UTF8(*What));
		fflush(stdout);
#endif
	}

	/** Refusals that won't change. */
	bool IsFinal(int32 Status)
	{
		return Status >= 400 && Status < 500 && Status != 408 && Status != 429;
	}

	FString FileOf(const FString& Name)
	{
		return FPaths::ConvertRelativePathToFull(FLocalFileNetworkReplayStreamer::GetDemoFullFilename(FLocalFileNetworkReplayStreamer::GetDefaultDemoSavePath(), Name));
	}
}

namespace SweepSnipe
{
	FReplayUploader::FReplayUploader(FResultReporter::FParams InParams) : Params(MoveTemp(InParams))
	{
		Params.Url.RemoveFromEnd(TEXT("/"));
	}

	FReplayUploader::~FReplayUploader()
	{
		FTSTicker::RemoveTicker(TickHandle);
		if (Request)
		{
			Request->OnProcessRequestComplete().Unbind();
			Request->CancelRequest();
		}
	}

	FString FReplayUploader::MakeBody(const FGuid& Match)
	{
		return FString::Printf(TEXT("{\"match\":\"%s\",\"version\":%d}"), *Match.ToString(EGuidFormats::DigitsWithHyphensLower), Replay::Version);
	}

	void FReplayUploader::Add(const FGuid& Match, const FString& File)
	{
		if (!IsEnabled())
		{
			return;
		}
		// Results are given up before this, so it won't wait in vain for long.
		Queue.Add({ Match, File, FPlatformTime::Seconds() + 2.0 * Params.GiveUpSeconds });
		if (!TickHandle.IsValid())
		{
			TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FReplayUploader::Tick), 0.1f);
		}
	}

	bool FReplayUploader::Tick(float DeltaSeconds)
	{
		if (Request)
		{
			return true;
		}
		const double Now = FPlatformTime::Seconds();
		while (!Queue.IsEmpty() && Now >= Queue[0].GiveUpTime)
		{
			Finish(TEXT("lost"));
		}
		if (Queue.IsEmpty())
		{
			TickHandle.Reset();
			return false;
		}
		FReplay& Next = Queue[0];
		if (!Next.bReady)
		{
			if (IsReady && !IsReady(Next.File))
			{
				return true;
			}
			Next.bReady = true;
			Next.GiveUpTime = Now + Params.GiveUpSeconds;
			NextTryTime = 0.0;
		}
		if (Now >= NextTryTime)
		{
			Tell(TEXT("replays"), [this](int32 Status, const FString& Content)
			{
				TSharedPtr<FJsonObject> Answer;
				FString Link;
				if (Status == 200 && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Content), Answer) && Answer.IsValid() && Answer->TryGetStringField(TEXT("url"), Link))
				{
					Upload(Link);
				}
				else
				{
					Fail(TEXT("asking where to send it"), Status, IsFinal(Status));
				}
			});
		}
		return true;
	}

	void FReplayUploader::Tell(const TCHAR* Path, TFunction<void(int32, const FString&)> OnAnswer)
	{
		const FString Body = MakeBody(Queue[0].Match);
		Request = FHttpModule::Get().CreateRequest().ToSharedPtr();
		Request->SetVerb(TEXT("POST"));
		Request->SetURL(FString::Printf(TEXT("%s/matches/%s/%s"), *Params.Url, *Params.Code, Path));
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		Request->SetHeader(TEXT("X-SweepSnipe-Signature"), FResultReporter::Sign(Body, Params.Key));
		Request->SetContentAsString(Body);
		Send(MoveTemp(OnAnswer));
	}

	void FReplayUploader::Upload(const FString& Link)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Queue[0].File) || Bytes.IsEmpty())
		{
			Finish(TEXT("missing its file"));
			return;
		}
		Request = FHttpModule::Get().CreateRequest().ToSharedPtr();
		Request->SetVerb(TEXT("PUT"));
		Request->SetURL(Link); // Never logged: whoever has it can write the file.
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/octet-stream"));
		Request->SetHeader(TEXT("x-ms-blob-type"), TEXT("BlockBlob"));
		Request->SetContent(MoveTemp(Bytes));
		Send([this](int32 Status, const FString&)
		{
			if (Status != 201)
			{
				Fail(TEXT("sending it"), Status, false); // Another link may do.
				return;
			}
			Tell(TEXT("replays/done"), [this](int32 DoneStatus, const FString&)
			{
				if (DoneStatus >= 200 && DoneStatus < 300)
				{
					Finish(TEXT("sent"));
				}
				else
				{
					Fail(TEXT("saying it's there"), DoneStatus, IsFinal(DoneStatus));
				}
			});
		});
	}

	void FReplayUploader::Send(TFunction<void(int32, const FString&)> OnAnswer)
	{
		Request->SetTimeout(TimeoutSeconds);
		Request->SetActivityTimeout(TimeoutSeconds);
		// The destructor unbinds this.
		Request->OnProcessRequestComplete().BindLambda([this, OnAnswer = MoveTemp(OnAnswer)](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
		{
			// Both live on while the answer starts another request in their place.
			const TFunction<void(int32, const FString&)> Answer = OnAnswer;
			const TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Old = MoveTemp(Request);
			Request.Reset();
			const int32 Status = bConnected && Response.IsValid() ? Response->GetResponseCode() : 0;
			Answer(Status, Status ? Response->GetContentAsString() : FString());
		});
		Request->ProcessRequest();
	}

	void FReplayUploader::Fail(const TCHAR* Doing, int32 Status, bool bFinal)
	{
		if (bFinal)
		{
			Finish(FString::Printf(TEXT("refused with %d, %s"), Status, Doing));
			return;
		}
		UE_LOG(LogSweepSnipeReplays, Log, TEXT("Answer %d, %s: trying again"), Status, Doing);
		NextTryTime = FPlatformTime::Seconds() + Params.RetrySeconds;
	}

	void FReplayUploader::Finish(const FString& What)
	{
		Say(FString::Printf(TEXT("%s: %s"), *What, *Queue[0].Match.ToString(EGuidFormats::DigitsWithHyphensLower)));
		if (!bKeepFiles)
		{
			IFileManager::Get().Delete(*Queue[0].File, false, false, true);
		}
		Queue.RemoveAt(0);
	}
}

bool UReplayUploaderSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return IsRunningDedicatedServer();
}

void UReplayUploaderSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	const UResultReporterSubsystem* Reporter = Collection.InitializeDependency<UResultReporterSubsystem>();
	Uploader = MakeUnique<SweepSnipe::FReplayUploader>(SweepSnipe::FResultReporter::ParamsFromEnvironment());
	Uploader->bKeepFiles = FParse::Param(FCommandLine::Get(), TEXT("RecordReplays"));
	Uploader->IsReady = [this, Reporter = TWeakObjectPtr<const UResultReporterSubsystem>(Reporter)](const FString& File)
	{
		return Written.Contains(FPaths::GetBaseFilename(File)) && !(Reporter.IsValid() && Reporter->IsBusy());
	};
	WrittenHandle = FLocalFileNetworkReplayStreamer::OnReplayFinishedWriting.AddUObject(this, &UReplayUploaderSubsystem::HandleWritten);
}

void UReplayUploaderSubsystem::Deinitialize()
{
	FLocalFileNetworkReplayStreamer::OnReplayFinishedWriting.Remove(WrittenHandle);
	Uploader.Reset();
	Super::Deinitialize();
}

FString UReplayUploaderSubsystem::BeginReplay()
{
	for (const FString& Name : Undecided)
	{
		Written.Remove(Name);
		if (!Uploader->bKeepFiles)
		{
			IFileManager::Get().Delete(*FileOf(Name), false, false, true);
		}
	}
	Undecided.Reset();
	const FString Name = FString::Printf(TEXT("Match-%s"), *FGuid::NewGuid().ToString(EGuidFormats::DigitsLower));
	Undecided.Add(Name);
	return Name;
}

void UReplayUploaderSubsystem::Add(const FGuid& Match, const FString& Name)
{
	Undecided.Remove(Name);
	Uploader->Add(Match, FileOf(Name));
}

void UReplayUploaderSubsystem::HandleWritten(const FString& Name, const FString& File)
{
	Written.Add(Name);
}

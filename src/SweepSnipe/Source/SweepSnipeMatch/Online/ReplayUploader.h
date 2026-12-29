// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Interfaces/IHttpRequest.h"
#include "Online/ResultReporter.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ReplayUploader.generated.h"

namespace SweepSnipe
{
	/**
	 * Sends the replays of matches to where they're kept, one at a time. The match service says where that is, once it has
	 * the match's result, and is told when the file is there. Tries again for a while, and deletes the file when it's done with it.
	 */
	class SWEEPSNIPEMATCH_API FReplayUploader
	{
	public:
		/** As for results. GiveUpSeconds counts from when a replay can be sent. */
		explicit FReplayUploader(FResultReporter::FParams InParams);
		~FReplayUploader();
		UE_NONCOPYABLE(FReplayUploader);

		/** Whether there's a match service to send replays to. */
		bool IsEnabled() const { return !Params.Url.IsEmpty() && !Params.Code.IsEmpty() && !Params.Key.IsEmpty(); }
		/** Match is its record's ID, and File its replay's full path. */
		void Add(const FGuid& Match, const FString& File);
		/** Something is still to be sent. */
		bool IsBusy() const { return !Queue.IsEmpty(); }

		/** Whether a file is complete, and the result of its match sent. Until then it waits. */
		TFunction<bool(const FString& File)> IsReady;
		/** Leave files where they are. */
		bool bKeepFiles = false;

		/** What the service is told about a replay. */
		static FString MakeBody(const FGuid& Match);

	private:
		struct FReplay
		{
			FGuid Match;
			FString File;
			double GiveUpTime = 0.0;
			bool bReady = false;
		};

		bool Tick(float DeltaSeconds);
		/** To the service, at /matches/<code>/<Path>. */
		void Tell(const TCHAR* Path, TFunction<void(int32 Status, const FString& Content)> OnAnswer);
		void Upload(const FString& Link);
		void Send(TFunction<void(int32 Status, const FString& Content)> OnAnswer);
		/** Not now: from the start, in a moment. Or never, if it's a refusal that won't change. */
		void Fail(const TCHAR* Doing, int32 Status, bool bFinal);
		void Finish(const FString& What);

		FResultReporter::FParams Params;
		TArray<FReplay> Queue;
		TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Request;
		double NextTryTime = 0.0;
		FTSTicker::FDelegateHandle TickHandle;
	};
}

/** The dedicated server's uploader. It belongs to the game instance, as replays mustn't be lost when the map changes. */
UCLASS()
class SWEEPSNIPEMATCH_API UReplayUploaderSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	bool IsEnabled() const { return Uploader && Uploader->IsEnabled(); }
	bool IsBusy() const { return Uploader && Uploader->IsBusy(); }

	/** A name for the replay of a match that may count. Deletes those before it whose match didn't. */
	FString BeginReplay();
	/** The match counts. The recording may still be running, but must end soon. */
	void Add(const FGuid& Match, const FString& Name);

private:
	void HandleWritten(const FString& Name, const FString& File);

	TUniquePtr<SweepSnipe::FReplayUploader> Uploader;
	/** Those the engine has written to the end. */
	TSet<FString> Written;
	/** Not known to count yet. */
	TArray<FString> Undecided;
	FDelegateHandle WrittenHandle;
};

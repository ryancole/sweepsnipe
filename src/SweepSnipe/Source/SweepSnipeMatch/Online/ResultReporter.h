// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Interfaces/IHttpRequest.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ResultReporter.generated.h"

namespace SweepSnipe
{
	class FRatingReader;

	/**
	 * Sends results of matches to the match service, one at a time, and tries again while it or its database isn't
	 * available: Azure's takes a minute to wake up. Signed with the key passes are checked with.
	 */
	class SWEEPSNIPEMATCH_API FResultReporter
	{
	public:
		struct FParams
		{
			/** The match service's address, this match's join code and its key. Without all three, nothing is sent. */
			FString Url;
			FString Code;
			FString Key;
			double RetrySeconds = 10.0;
			/** How long after the match to give up on its result. */
			double GiveUpSeconds = 180.0;
		};

		explicit FResultReporter(FParams InParams);
		~FResultReporter();
		UE_NONCOPYABLE(FResultReporter);

		/** From the environment, where the service puts them. */
		static FParams ParamsFromEnvironment();

		void Add(const FString& Json);
		/** Something is still to be sent. */
		bool IsBusy() const { return !Queue.IsEmpty(); }

		/** The service has stored a result. */
		TFunction<void()> OnSent;

		/** In hexadecimal, as the service checks it (PassSigner.IsSigned). */
		static FString Sign(const FString& Json, const FString& Key);

	private:
		struct FResult
		{
			FString Json;
			double GiveUpTime = 0.0;
		};

		bool Tick(float DeltaSeconds);
		void Send();
		void HandleAnswer(int32 Status);

		FParams Params;
		TArray<FResult> Queue;
		TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Request;
		double NextTryTime = 0.0;
		FTSTicker::FDelegateHandle TickHandle;
	};
}

/** The dedicated server's reporter, and what it reads players' ratings with. It belongs to the game instance, as results mustn't be lost when the map changes. */
UCLASS()
class SWEEPSNIPEMATCH_API UResultReporterSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	void Add(const FString& Json);
	bool IsBusy() const { return Reporter && Reporter->IsBusy(); }

	/** OnRating has the answer, at once if it's known, if there ever is one. */
	void AskRating(const FString& Account);

	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnRating, const FString& /* Account */, int32 /* Rating */);
	FOnRating OnRating;
	/** Matches have changed ratings: ask again. */
	FSimpleMulticastDelegate OnRatingsChanged;

private:
	TUniquePtr<SweepSnipe::FResultReporter> Reporter;
	TSharedPtr<SweepSnipe::FRatingReader> Ratings;
};

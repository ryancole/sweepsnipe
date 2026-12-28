// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Interfaces/IHttpRequest.h"
#include "Online/ResultReporter.h"

namespace SweepSnipe
{
	/**
	 * Asks the match service for players' ratings, one at a time, and tries again while its database wakes up. Signed as
	 * results are. Nothing depends on the answers: they're only for showing.
	 */
	class SWEEPSNIPEMATCH_API FRatingReader
	{
	public:
		/** The same as for results. GiveUpSeconds is from when a rating was asked for. */
		explicit FRatingReader(FResultReporter::FParams InParams);
		~FRatingReader();
		UE_NONCOPYABLE(FRatingReader);

		/** OnRating has the answer, if there is one. A rating that's known already is only asked for again after Forget. */
		void Ask(const FString& Account);
		/** What was known may have changed, as after a match. */
		void Forget() { Known.Reset(); }
		bool IsBusy() const { return !Queue.IsEmpty(); }

		TFunction<void(const FString& Account, int32 Rating)> OnRating;

	private:
		struct FQuestion
		{
			FString Account;
			double GiveUpTime = 0.0;
		};

		bool Tick(float DeltaSeconds);
		void Send();
		void HandleAnswer(int32 Status, const FString& Content);

		FResultReporter::FParams Params;
		TMap<FString, int32> Known;
		TArray<FQuestion> Queue;
		TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Request;
		double NextTryTime = 0.0;
		FTSTicker::FDelegateHandle TickHandle;
	};
}

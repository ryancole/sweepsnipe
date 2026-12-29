// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/MatchHistory.h"
#include "Online/StatsService.h"
#include "Replay/MatchReplay.h"
#include "Settings/SweepSnipeSettings.h"

#define LOCTEXT_NAMESPACE "SweepSnipeHistory"

namespace SweepSnipe::MatchHistory
{
	namespace
	{
		FText MapName(const FString& Map)
		{
			const FPlayableMap* Known = USweepSnipeSettings::Get().Maps.FindByPredicate([&Map](const FPlayableMap& Playable) { return Playable.Map.GetAssetName() == Map; });
			return Known ? Known->DisplayName : FText::FromString(Map);
		}

		FText Ago(const FTimespan& Time)
		{
			if (Time.GetTotalMinutes() < 1.0) // Or later than now, by a clock that's off.
			{
				return LOCTEXT("JustNow", "just now");
			}
			if (Time.GetTotalHours() < 1.0)
			{
				return FText::Format(LOCTEXT("Minutes", "{0} {0}|plural(one=minute,other=minutes) ago"), FMath::FloorToInt32(Time.GetTotalMinutes()));
			}
			if (Time.GetTotalDays() < 1.0)
			{
				return FText::Format(LOCTEXT("Hours", "{0} {0}|plural(one=hour,other=hours) ago"), FMath::FloorToInt32(Time.GetTotalHours()));
			}
			return FText::Format(LOCTEXT("Days", "{0} {0}|plural(one=day,other=days) ago"), FMath::FloorToInt32(Time.GetTotalDays()));
		}
	}

	FText Title(const FPastMatch& Match)
	{
		return FText::Format(LOCTEXT("Title", "{0} {1} \u2013 {2} against {3}"), Match.bWon ? LOCTEXT("Won", "Won") : LOCTEXT("Lost", "Lost"), Match.Kills, Match.OpponentKills,
			Match.Opponent.IsEmpty() ? LOCTEXT("Unnamed", "someone") : FText::FromString(Match.Opponent));
	}

	FText Detail(const FPastMatch& Match, const FDateTime& UtcNow)
	{
		TArray<FText> Parts = { MapName(Match.Map), Ago(UtcNow - Match.EndedAt) };
		if (Match.bLeft)
		{
			Parts.Add(Match.bWon ? LOCTEXT("TheyLeft", "they left") : LOCTEXT("YouLeft", "you left"));
		}
		if (Match.RatingChange)
		{
			FNumberFormattingOptions Signed;
			Signed.SetAlwaysSign(true);
			Parts.Add(FText::Format(LOCTEXT("Rating", "rating {0}"), FText::AsNumber(*Match.RatingChange, &Signed)));
		}
		return FText::Join(LOCTEXT("Comma", ", "), Parts);
	}

	FText Replay(const FPastMatch& Match)
	{
		return Match.ReplayVersion == 0 ? FText::GetEmpty() : Match.ReplayVersion == SweepSnipe::Replay::Version ? LOCTEXT("Watch", "Watch") : LOCTEXT("OtherVersion", "Other version");
	}

	FText WhyNot(const FPastMatch& Match)
	{
		if (Match.ReplayVersion == 0)
		{
			return LOCTEXT("NoReplay", "This match has no replay. They're kept for 30 days.");
		}
		if (Match.ReplayVersion < SweepSnipe::Replay::Version)
		{
			return LOCTEXT("OldReplay", "This replay is from an older version of the game, which this one can't play.");
		}
		return Match.ReplayVersion > SweepSnipe::Replay::Version ? LOCTEXT("NewReplay", "This replay is from a newer version of the game. Update it to watch.") : FText::GetEmpty();
	}
}

#undef LOCTEXT_NAMESPACE

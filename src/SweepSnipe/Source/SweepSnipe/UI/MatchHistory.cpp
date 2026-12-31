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
		const FText Result = Match.bWon ? LOCTEXT("Won", "Won") : LOCTEXT("Lost", "Lost");
		if (!Match.IsDuel())
		{
			return FText::Format(LOCTEXT("TeamTitle", "{0} {1} \u2013 {2}, {3} against {4}"), Result, Match.TeamKills, Match.OpponentKills, Match.TeamSize, Match.Opponents);
		}
		return FText::Format(LOCTEXT("Title", "{0} {1} \u2013 {2} against {3}"), Result, Match.Kills, Match.OpponentKills,
			Match.Opponent.IsEmpty() ? LOCTEXT("Unnamed", "someone") : FText::FromString(Match.Opponent));
	}

	FText Detail(const FPastMatch& Match, const FDateTime& UtcNow)
	{
		TArray<FText> Parts = { MapName(Match.Map), Ago(UtcNow - Match.EndedAt) };
		if (!Match.IsDuel())
		{
			Parts.Add(FText::Format(LOCTEXT("OwnKills", "{0} {0}|plural(one=kill,other=kills)"), Match.Kills));
		}
		if (Match.bLeft && !Match.IsDuel())
		{
			Parts.Add(LOCTEXT("TeamLeft", "a team left"));
		}
		else if (Match.bLeft)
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

	FText Replay(int32 ReplayVersion)
	{
		return ReplayVersion == 0 ? FText::GetEmpty() : ReplayVersion == SweepSnipe::Replay::Version ? LOCTEXT("Watch", "Watch") : LOCTEXT("OtherVersion", "Other version");
	}

	FText WhyNot(int32 ReplayVersion)
	{
		if (ReplayVersion == 0)
		{
			return LOCTEXT("NoReplay", "This match has no replay. They're kept for 30 days.");
		}
		if (ReplayVersion < SweepSnipe::Replay::Version)
		{
			return LOCTEXT("OldReplay", "This replay is from an older version of the game, which this one can't play.");
		}
		return ReplayVersion > SweepSnipe::Replay::Version ? LOCTEXT("NewReplay", "This replay is from a newer version of the game. Update it to watch.") : FText::GetEmpty();
	}

	FText Title(const FSavedClip& Clip)
	{
		return FText::Format(LOCTEXT("ClipTitle", "{0}, {1}"), SweepSnipe::Replay::FKill::LabelText(Clip.Clip.Label), MapName(Clip.Map));
	}

	FText Detail(const FSavedClip& Clip, const FDateTime& UtcNow)
	{
		return FText::Format(LOCTEXT("ClipDetail", "{0} s, saved {1}"), FMath::RoundToInt(Clip.Clip.End - Clip.Clip.Start), Ago(UtcNow - Clip.CreatedAt));
	}
}

#undef LOCTEXT_NAMESPACE

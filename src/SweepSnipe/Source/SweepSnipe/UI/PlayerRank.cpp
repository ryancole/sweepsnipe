// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/PlayerRank.h"

#define LOCTEXT_NAMESPACE "SweepSnipeRank"

namespace
{
	/** Where the second rank starts, and how much further each of the others does. Everyone starts at 1200, a Sergeant. */
	constexpr int64 SecondFrom = 1050;
	constexpr int64 Step = 25;

	struct FRankFamily
	{
		FText Name;
		/** With the grade after it, the name of the icon: those of the files in Content/SweepSnipe/UI. */
		const TCHAR* Icon;
		int32 Grades;
		/** What the fourth grade is called. */
		FText FourthName;
	};

	TArray<FPlayerRank> MakeRanks()
	{
		const FRankFamily Families[] = {
			{ LOCTEXT("Recruit", "Recruit"), TEXT("RankRecruit"), 1 },
			{ LOCTEXT("Apprentice", "Apprentice"), TEXT("RankApprentice"), 2 },
			{ LOCTEXT("Private", "Private"), TEXT("RankPrivate"), 2 },
			{ LOCTEXT("Corporal", "Corporal"), TEXT("RankCorporal"), 2 },
			{ LOCTEXT("Sergeant", "Sergeant"), TEXT("RankSergeant"), 3 },
			{ LOCTEXT("GunnerySergeant", "Gunnery Sergeant"), TEXT("RankGunnerySergeant"), 4, LOCTEXT("MasterSergeant", "Master Sergeant") },
			{ LOCTEXT("Lieutenant", "Lieutenant"), TEXT("RankLieutenant"), 4, LOCTEXT("FirstLieutenant", "First Lieutenant") },
			{ LOCTEXT("Captain", "Captain"), TEXT("RankCaptain"), 4, LOCTEXT("StaffCaptain", "Staff Captain") },
			{ LOCTEXT("Major", "Major"), TEXT("RankMajor"), 4, LOCTEXT("FieldMajor", "Field Major") },
			{ LOCTEXT("Commander", "Commander"), TEXT("RankCommander"), 4, LOCTEXT("StrikeCommander", "Strike Commander") },
			{ LOCTEXT("Colonel", "Colonel"), TEXT("RankColonel"), 4, LOCTEXT("ForceColonel", "Force Colonel") },
			{ LOCTEXT("Brigadier", "Brigadier"), TEXT("RankBrigadier"), 4, LOCTEXT("BrigadierGeneral", "Brigadier General") },
			{ LOCTEXT("General", "General"), TEXT("RankGeneral"), 4, LOCTEXT("FiveStarGeneral", "5 Star General") },
		};
		TArray<FPlayerRank> Ranks;
		for (const FRankFamily& Family : Families)
		{
			for (int32 Grade = 1; Grade <= Family.Grades; ++Grade)
			{
				FPlayerRank& Rank = Ranks.AddDefaulted_GetRef();
				Rank.Name = Grade == 1 ? Family.Name : Grade == 4 ? Family.FourthName : FText::Format(LOCTEXT("Graded", "{0}, grade {1}"), Family.Name, Grade);
				Rank.Title = Grade == 4 ? Family.FourthName : Family.Name;
				Rank.GradeText = Family.Grades == 1 || Grade == 4 ? FText::GetEmpty() : FText::Format(LOCTEXT("Grade", "Grade {0}"), Grade);
				Rank.From = Ranks.Num() == 1 ? 0 : SecondFrom + Step * (Ranks.Num() - 2);
				Rank.Icon = FName(FString::Printf(TEXT("%s%d"), Family.Icon, Grade));
			}
		}
		return Ranks;
	}
}

TConstArrayView<FPlayerRank> FPlayerRank::GetAll()
{
	static const TArray<FPlayerRank> Ranks = MakeRanks();
	return Ranks;
}

const FPlayerRank& FPlayerRank::Of(int64 Rating)
{
	const TConstArrayView<FPlayerRank> Ranks = GetAll();
	int32 Index = Ranks.Num() - 1;
	while (Index > 0 && Rating < Ranks[Index].From)
	{
		--Index;
	}
	return Ranks[Index];
}

const FPlayerRank* FPlayerRank::GetNext() const
{
	return GetAll().FindByPredicate([this](const FPlayerRank& Other) { return Other.From > From; });
}

FText FPlayerRank::ChangeText(int32 Change)
{
	return Change == 0 ? FText::GetEmpty() : FText::AsNumber(Change, &FNumberFormattingOptions().SetAlwaysSign(true));
}

#undef LOCTEXT_NAMESPACE

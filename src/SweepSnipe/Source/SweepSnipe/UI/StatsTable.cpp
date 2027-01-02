// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/StatsTable.h"
#include "Online/StatsService.h"
#include "UI/HudStyle.h"
#include "UI/MenuStyle.h"
#include "UI/PlayerRank.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SweepSnipeStats"

namespace SweepSnipe::StatsTable
{
	namespace
	{
		/** Between the menu's two: its dim one is hard to read where the floor behind is bright. */
		const FLinearColor LabelColor(0.65f, 0.72f, 0.78f, 1.f);

		FText Ratio(int64 Part, int64 Whole)
		{
			return Whole > 0 ? FText::AsPercent(double(Part) / double(Whole)) : LOCTEXT("None", "-");
		}

		FText Duration(int64 Seconds)
		{
			const int64 Minutes = Seconds / 60;
			return Minutes >= 60 ? FText::Format(LOCTEXT("Hours", "{0} h {1} min"), Minutes / 60, Minutes % 60) : FText::Format(LOCTEXT("Minutes", "{0} min"), Minutes);
		}

		FText KillsPerDeath(const FPlayerStats& Stats)
		{
			if (Stats.Deaths == 0)
			{
				return LOCTEXT("None", "-");
			}
			FNumberFormattingOptions Format;
			Format.SetMinimumFractionalDigits(2).SetMaximumFractionalDigits(2);
			return FText::AsNumber(double(Stats.Kills) / double(Stats.Deaths), &Format);
		}
	}

	TArray<FLine> Overall(const FPlayerStats& Stats)
	{
		return {
			{ LOCTEXT("Matches", "Matches"), FText::AsNumber(Stats.Matches) },
			{ LOCTEXT("Wins", "Wins"), FText::AsNumber(Stats.Wins) },
			{ LOCTEXT("WinRate", "Win rate"), Ratio(Stats.Wins, Stats.Matches) },
			{ LOCTEXT("TimePlayed", "Time played"), Duration(Stats.Seconds) },
			{ LOCTEXT("Kills", "Kills"), FText::AsNumber(Stats.Kills) },
			{ LOCTEXT("Deaths", "Deaths"), FText::AsNumber(Stats.Deaths) },
			{ LOCTEXT("KillsPerDeath", "Kills per death"), KillsPerDeath(Stats) },
			{ LOCTEXT("Accuracy", "Rifle accuracy"), Ratio(Stats.ShotsHit, Stats.ShotsFired) },
		};
	}

	TArray<FLine> KillsByWeapon(const FPlayerStats& Stats)
	{
		return {
			{ LOCTEXT("Rifle", "Rifle"), FText::AsNumber(Stats.RifleKills) },
			{ LOCTEXT("Headshots", "Rifle, to the head"), FText::AsNumber(Stats.HeadshotKills) },
			{ LOCTEXT("Grenade", "Sticky grenade"), FText::AsNumber(Stats.GrenadeKills) },
			{ LOCTEXT("Rocket", "Rocket launcher"), FText::AsNumber(Stats.RocketKills) },
			{ LOCTEXT("Melee", "Melee"), FText::AsNumber(Stats.MeleeKills) },
		};
	}

	TSharedRef<SWidget> Make(const FPlayerStats& Stats)
	{
		const FPlayerRank& Rank = FPlayerRank::Of(Stats.Rating);
		const TSharedRef<SVerticalBox> Table = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(MenuStyle::RowPadding, 14.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ SNew(SImage).Image(HudStyle::Brush(Rank.Icon)) ]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(18.f, 0.f, 0.f, 0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Text(Rank.Title).Font(MenuStyle::Font(22)).ColorAndOpacity(FLinearColor::White) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
					[
						SNew(STextBlock).Text(FText::Format(LOCTEXT("Rating", "Rating {0}"), Stats.Rating)).Font(MenuStyle::Font(14)).ColorAndOpacity(MenuStyle::Accent)
					]
					+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Text(Rank.GradeText).Visibility(Rank.GradeText.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible).Font(MenuStyle::Font(12, false)).ColorAndOpacity(LabelColor) ]
				]
			];
		auto AddLines = [&Table](const TArray<FLine>& Lines)
		{
			for (const FLine& Line : Lines)
			{
				Table->AddSlot().AutoHeight().Padding(MenuStyle::RowPadding, 3.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)[ SNew(STextBlock).Text(Line.Label).Font(MenuStyle::Font(14, false)).ColorAndOpacity(LabelColor) ]
					+ SHorizontalBox::Slot().AutoWidth()[ SNew(STextBlock).Text(Line.Value).Font(MenuStyle::Font(14, false)).ColorAndOpacity(FLinearColor::White) ]
				];
			}
		};
		Table->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[ MenuStyle::Section(LOCTEXT("Overall", "OVERALL")) ];
		AddLines(Overall(Stats));
		Table->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 6.f)[ MenuStyle::Section(LOCTEXT("ByWeapon", "KILLS BY WEAPON")) ];
		AddLines(KillsByWeapon(Stats));
		Table->AddSlot().AutoHeight()[ SNew(SSpacer).Size(FVector2D(0.0, 10.0)) ];
		return Table;
	}
}

#undef LOCTEXT_NAMESPACE

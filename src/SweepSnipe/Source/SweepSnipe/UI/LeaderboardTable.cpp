// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/LeaderboardTable.h"
#include "Online/StatsService.h"
#include "UI/HudStyle.h"
#include "UI/MenuStyle.h"
#include "UI/PlayerRank.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SweepSnipeLeaderboard"

namespace SweepSnipe::LeaderboardTable
{
	namespace
	{
		/** As on the stats page. */
		const FLinearColor DetailColor(0.65f, 0.72f, 0.78f, 1.f);
		const FLinearColor OwnPlate = MenuStyle::Accent.CopyWithNewOpacity(0.22f);

		TSharedRef<SWidget> MakeOwn(const FLeaderboard& Leaderboard)
		{
			const TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(OwnPlace(Leaderboard)).Font(MenuStyle::Font(22)).ColorAndOpacity(FLinearColor::White)
				];
			if (!Leaderboard.Own)
			{
				Lines->AddSlot().AutoHeight().Padding(0.f, 2.f)
				[
					SNew(STextBlock).Text(LOCTEXT("HowTo", "Finish a duel from matchmaking to get a place.")).Font(MenuStyle::Font(14, false)).ColorAndOpacity(DetailColor)
				];
				return Lines;
			}
			const FPlayerRank& Rank = FPlayerRank::Of(Leaderboard.Own->Rating);
			Lines->AddSlot().AutoHeight().Padding(0.f, 2.f)
			[
				SNew(STextBlock).Text(Rank.Name).Font(MenuStyle::Font(14)).ColorAndOpacity(MenuStyle::Accent)
			];
			Lines->AddSlot().AutoHeight()
			[
				SNew(STextBlock).Text(FText::Format(LOCTEXT("Rating", "Rating {0}"), Leaderboard.Own->Rating)).Font(MenuStyle::Font(12, false)).ColorAndOpacity(DetailColor)
			];
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ SNew(SImage).Image(HudStyle::Brush(Rank.Icon)) ]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(18.f, 0.f, 0.f, 0.f)[ Lines ];
		}

		TSharedRef<SWidget> MakeRow(const FLeaderboardEntry& Entry)
		{
			const bool bNamed = !Entry.Name.IsEmpty();
			return SNew(SBorder).BorderImage(MenuStyle::White()).BorderBackgroundColor(Entry.bYou ? OwnPlate : FLinearColor::Transparent).Padding(MenuStyle::RowPadding, 3.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(34.f)
						[
							SNew(STextBlock).Text(FText::AsNumber(Entry.Place)).Font(MenuStyle::Font(14)).ColorAndOpacity(DetailColor)
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(30.f).HeightOverride(30.f)
						[
							SNew(SImage).Image(HudStyle::Brush(FPlayerRank::Of(Entry.Rating).Icon))
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(12.f, 0.f)
					[
						SNew(STextBlock).Text(bNamed ? FText::FromString(Entry.Name) : LOCTEXT("Unnamed", "Unknown name")).Font(MenuStyle::Font(14, Entry.bYou))
						.ColorAndOpacity(bNamed ? FLinearColor::White : DetailColor).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(FText::AsNumber(Entry.Rating)).Font(MenuStyle::Font(14)).ColorAndOpacity(FLinearColor::White)
					]
				];
		}
	}

	FText OwnPlace(const FLeaderboard& Leaderboard)
	{
		return Leaderboard.Own ? FText::Format(LOCTEXT("OwnPlace", "#{0} of {1}"), Leaderboard.Own->Place, Leaderboard.Players) : LOCTEXT("NoPlace", "You have no place yet");
	}

	TSharedRef<SWidget> Make(const FLeaderboard& Leaderboard)
	{
		const TSharedRef<SVerticalBox> Table = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(MenuStyle::RowPadding, 14.f)[ MakeOwn(Leaderboard) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[ MenuStyle::Section(LOCTEXT("Top", "BEST PLAYERS")) ];
		for (const FLeaderboardEntry& Entry : Leaderboard.Top)
		{
			Table->AddSlot().AutoHeight()[ MakeRow(Entry) ];
		}
		Table->AddSlot().AutoHeight()[ SNew(SSpacer).Size(FVector2D(0.0, 8.0)) ];
		return Table;
	}
}

#undef LOCTEXT_NAMESPACE

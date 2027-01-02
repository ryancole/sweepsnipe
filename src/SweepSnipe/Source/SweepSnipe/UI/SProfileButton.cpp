// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SProfileButton.h"
#include "UI/HudStyle.h"
#include "UI/MenuStyle.h"
#include "UI/PlayerRank.h"
#include "UI/SPlateButton.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SweepSnipeProfile"

using namespace SweepSnipe;

void SProfileButton::Construct(const FArguments& InArgs)
{
	const TAttribute<TOptional<int64>> Rating = InArgs._Rating;
	ChildSlot
	[
		SAssignNew(Button, SPlateButton).OnClicked(InArgs._OnClicked)
		[
			SNew(SBox).WidthOverride(MenuStyle::ProfileButtonWidth).HeightOverride(MenuStyle::PlayerRowHeight)
			[
				SNew(SHorizontalBox)
				// The mark that rows have.
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(4.f)
					[
						SNew(SImage).Image(MenuStyle::White())
						.ColorAndOpacity_Lambda([this, IsCurrent = InArgs._IsCurrent]() { return FSlateColor(IsCurrent.Get(false) ? MenuStyle::Current : IsLit() ? MenuStyle::Accent : MenuStyle::MyPlate); })
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SBorder).BorderImage(MenuStyle::White()).Padding(FMargin(14.f, 0.f)).VAlign(VAlign_Center)
					.BorderBackgroundColor_Lambda([this]() { return FSlateColor(IsLit() ? MenuStyle::MyLitPlate : MenuStyle::MyPlate); })
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(InArgs._Name.IsEmpty() ? LOCTEXT("Profile", "Profile") : InArgs._Name).Font(MenuStyle::Font(16)).ColorAndOpacity(MenuStyle::Text)
							.OverflowPolicy(ETextOverflowPolicy::Ellipsis) // Names can be long.
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Font(MenuStyle::Font(11, false)).ColorAndOpacity(MenuStyle::PlateLabel)
							.Text_Lambda([Rating]()
							{
								const TOptional<int64> Known = Rating.Get();
								return Known ? FPlayerRank::Of(*Known).Name : LOCTEXT("Unknown", "Stats, past matches and clips");
							})
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(MenuStyle::RatingWidth)
					.Visibility_Lambda([Rating]() { return Rating.Get() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					[
						SNew(SBorder).BorderImage(MenuStyle::White()).BorderBackgroundColor(MenuStyle::RatingPlate).Padding(FMargin(10.f, 0.f)).VAlign(VAlign_Center)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								SNew(SBox).WidthOverride(MenuStyle::RankIconSize).HeightOverride(MenuStyle::RankIconSize)
								[
									SNew(SImage).Image_Lambda([Rating]() { return Rating.Get() ? HudStyle::Brush(FPlayerRank::Of(*Rating.Get()).Icon) : FStyleDefaults::GetNoBrush(); })
								]
							]
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
							[
								SNew(STextBlock).Font(MenuStyle::Font(16)).ColorAndOpacity(MenuStyle::Text)
								.Text_Lambda([Rating]() { return Rating.Get() ? FText::AsNumber(*Rating.Get()) : FText::GetEmpty(); })
							]
						]
					]
				]
			]
		]
	];
}

TSharedRef<SWidget> SProfileButton::GetFocusTarget() const
{
	return Button.ToSharedRef();
}

bool SProfileButton::IsLit() const
{
	return Button->IsLit();
}

#undef LOCTEXT_NAMESPACE

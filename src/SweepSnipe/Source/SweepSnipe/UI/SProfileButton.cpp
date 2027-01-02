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
	const TAttribute<bool> IsCurrent = InArgs._IsCurrent;
	ChildSlot
	[
		SAssignNew(Button, SPlateButton).OnClicked(InArgs._OnClicked)
		[
			SNew(SBox).WidthOverride(MenuStyle::ProfileButtonWidth).HeightOverride(MenuStyle::PlayerRowHeight)
			[
				SNew(SHorizontalBox)
				// A mark, for when it's lit.
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(4.f)
					[
						SNew(SImage).Image(MenuStyle::White())
						.ColorAndOpacity_Lambda([this, IsCurrent]() { return FSlateColor(IsCurrent.Get(false) ? MenuStyle::Text : IsLit() ? MenuStyle::Accent : MenuStyle::MyPlate); })
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SBorder).BorderImage(MenuStyle::White()).Padding(FMargin(8.f, 0.f, 10.f, 0.f)).VAlign(VAlign_Center)
					.BorderBackgroundColor_Lambda([this, IsCurrent]() { return FSlateColor(IsCurrent.Get(false) ? MenuStyle::Text : IsLit() ? MenuStyle::MyLitPlate : MenuStyle::MyPlate); })
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
						[
							SNew(SBox).WidthOverride(MenuStyle::RankIconSize).HeightOverride(MenuStyle::RankIconSize)
							.Visibility_Lambda([Rating]() { return Rating.Get() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
							[
								// Ranks' icons are made for dark backgrounds.
								SNew(SBorder).BorderImage(MenuStyle::White()).Padding(0.f)
								.BorderBackgroundColor_Lambda([IsCurrent]() { return FSlateColor(IsCurrent.Get(false) ? MenuStyle::RatingPlate : FLinearColor::Transparent); })
								[
									SNew(SImage).Image_Lambda([Rating]() { return Rating.Get() ? HudStyle::Brush(FPlayerRank::Of(*Rating.Get()).Icon) : FStyleDefaults::GetNoBrush(); })
								]
							]
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock).Text(InArgs._Name.IsEmpty() ? LOCTEXT("Profile", "Profile") : InArgs._Name).Font(MenuStyle::Font(15))
								.ColorAndOpacity_Lambda([IsCurrent]() { return FSlateColor(IsCurrent.Get(false) ? MenuStyle::Background : MenuStyle::Text); })
								.OverflowPolicy(ETextOverflowPolicy::Ellipsis) // Names can be long.
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock).Font(MenuStyle::Font(12, false))
								.ColorAndOpacity_Lambda([IsCurrent]() { return FSlateColor(IsCurrent.Get(false) ? MenuStyle::Background : MenuStyle::PlateLabel); })
								.Text_Lambda([Rating]() { return Rating.Get() ? FText::AsNumber(*Rating.Get()) : LOCTEXT("Unknown", "Stats and clips"); })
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

// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SSettingsButton.h"
#include "UI/HudStyle.h"
#include "UI/MenuStyle.h"
#include "UI/SPlateButton.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

using namespace SweepSnipe;

void SSettingsButton::Construct(const FArguments& InArgs)
{
	ChildSlot
	[
		SAssignNew(Button, SPlateButton).OnClicked(InArgs._OnClicked)
		[
			SNew(SBox).WidthOverride(MenuStyle::SettingsButtonWidth).HeightOverride(MenuStyle::PlayerRowHeight)
			[
				SNew(SHorizontalBox)
				// The mark that rows have.
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(4.f)
					[
						SNew(SImage).Image(MenuStyle::White())
						.ColorAndOpacity_Lambda([this, IsCurrent = InArgs._IsCurrent]() { return FSlateColor(IsCurrent.Get(false) ? MenuStyle::Current : Button->IsLit() ? MenuStyle::Accent : MenuStyle::MyPlate); })
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SBorder).BorderImage(MenuStyle::White()).Padding(FMargin(0.f, 0.f, 4.f, 0.f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
					.BorderBackgroundColor_Lambda([this]() { return FSlateColor(Button->IsLit() ? MenuStyle::MyLitPlate : MenuStyle::MyPlate); })
					[
						SNew(SImage).Image(HudStyle::Brush("Cog")).ColorAndOpacity(MenuStyle::Text)
					]
				]
			]
		]
	];
}
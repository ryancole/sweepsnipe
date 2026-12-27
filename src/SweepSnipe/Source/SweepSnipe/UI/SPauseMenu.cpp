// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SPauseMenu.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "UI/MenuStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SweepSnipeMenu"

using namespace SweepSnipe;

void SPauseMenu::Construct(const FArguments& InArgs)
{
	OnResume = InArgs._OnResume;
	const FString Code = InArgs._Travel.IsValid() ? InArgs._Travel->GetJoinCode() : FString();
	Build(InArgs._Travel, InArgs._OnLeave, InArgs._OnQuit,
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SImage).Image(MenuStyle::White()).ColorAndOpacity(MenuStyle::Background.CopyWithNewOpacity(0.75f))
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(80.f, 0.f)
		[
			SNew(SBox).WidthOverride(460.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text_Lambda([this]() { return GetTitle(LOCTEXT("PauseTitle", "Menu")); }).Font(MenuStyle::Font(40)).ColorAndOpacity(MenuStyle::Text)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 20.f)
				[
					SNew(STextBlock).Font(MenuStyle::Font(14, false)).ColorAndOpacity(MenuStyle::Accent)
					.Text(Code.IsEmpty() ? FText::GetEmpty() : FText::Format(LOCTEXT("Code", "Join code {0}"), FText::FromString(Code)))
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					MakeRows()
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 22.f, 0.f, 0.f)
				[
					SNew(STextBlock).Text_Lambda([this]() { return GetNotice(); }).Font(MenuStyle::Font(14, false)).ColorAndOpacity(MenuStyle::Dim).AutoWrapText(true)
				]
			]
		]);
}

void SPauseMenu::AddMainRows()
{
	AddButton(LOCTEXT("Resume", "Resume"), FText::GetEmpty(), OnResume);
}

FReply SPauseMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (!IsOnFriendsPage() && (InKeyEvent.GetKey() == EKeys::Escape || InKeyEvent.GetKey() == EKeys::F10))
	{
		OnResume.ExecuteIfBound();
		return FReply::Handled();
	}
	return SMatchMenu::OnKeyDown(MyGeometry, InKeyEvent);
}

#undef LOCTEXT_NAMESPACE

// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SPauseMenu.h"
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

	ChildSlot
	[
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
					SNew(STextBlock).Text(LOCTEXT("PauseTitle", "Menu")).Font(MenuStyle::Font(40)).ColorAndOpacity(MenuStyle::Text)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 20.f)
				[
					SNew(STextBlock).Text(InArgs._Detail).Font(MenuStyle::Font(14, false)).ColorAndOpacity(MenuStyle::Accent)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SAssignNew(ResumeButton, SMenuButton).Label(LOCTEXT("Resume", "Resume")).OnClicked(InArgs._OnResume)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SMenuButton).Label(LOCTEXT("Leave", "Leave to main menu")).OnClicked(InArgs._OnLeave)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SMenuButton).Label(LOCTEXT("QuitGame", "Quit game")).OnClicked(InArgs._OnQuit)
				]
			]
		]
	];
}

FReply SPauseMenu::OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent)
{
	return FReply::Handled().SetUserFocus(ResumeButton->GetFocusTarget(), InFocusEvent.GetCause());
}

FReply SPauseMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape || InKeyEvent.GetKey() == EKeys::F10)
	{
		OnResume.ExecuteIfBound();
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

#undef LOCTEXT_NAMESPACE

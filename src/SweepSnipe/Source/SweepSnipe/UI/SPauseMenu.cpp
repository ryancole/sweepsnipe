// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SPauseMenu.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "Widgets/SNullWidget.h"

#define LOCTEXT_NAMESPACE "SweepSnipeMenu"

void SPauseMenu::Construct(const FArguments& InArgs)
{
	OnResume = InArgs._OnResume;
	Build(InArgs._Travel, LOCTEXT("PauseTitle", "Menu"), 0.75f, SNullWidget::NullWidget, InArgs._OnLeave, InArgs._OnQuit);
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

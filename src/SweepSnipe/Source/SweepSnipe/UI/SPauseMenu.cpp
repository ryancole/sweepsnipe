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
	const TSharedRef<SWidget> Menu = MakeRows();
	const TSharedRef<SWidget> Open = MakeSideRows();
	MenuStyle::LinkColumn(Menu, EUINavigation::Right, [this]() { return GetSideFocus(); });
	MenuStyle::LinkColumn(Open, EUINavigation::Left, [this]() { return GetRowFocus(); });
	Build(InArgs._Travel, InArgs._OnLeave,
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SImage).Image(MenuStyle::White()).ColorAndOpacity(MenuStyle::Background.CopyWithNewOpacity(0.75f))
		]
		+ SOverlay::Slot()
		[
			MenuStyle::TopBar(MenuStyle::Title(LOCTEXT("PauseTitle", "MENU"), Code.IsEmpty() ? FText::GetEmpty() : FText::Format(LOCTEXT("Code", "Join code {0}"), FText::FromString(Code))))
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(MenuStyle::Side, MenuStyle::Top, 0.f, 0.f)
		[
			SNew(SBox).WidthOverride(MenuStyle::CardWidth)[ Menu ]
		]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, MenuStyle::Top, MenuStyle::Side, 0.f)
		[
			SNew(SBox).WidthOverride(MenuStyle::ColumnWidth)[ Open ]
		]
		+ SOverlay::Slot()[ MakeExits() ]
		+ SOverlay::Slot()
		[
			MenuStyle::Info({ { TAttribute<FText>::CreateSPLambda(this, [this]() { return GetNotice(); }) } })
		]);
}

void SPauseMenu::AddMainRows()
{
	AddRow(SNew(SMenuButton).Look(EMenuButtonLook::Card).Label(LOCTEXT("Resume", "Resume")).OnClicked(KeepingAlive(OnResume)));
}

FReply SPauseMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (!IsSideOpen() && (InKeyEvent.GetKey() == EKeys::Escape || InKeyEvent.GetKey() == EKeys::F10))
	{
		OnResume.ExecuteIfBound();
		return FReply::Handled();
	}
	return SMatchMenu::OnKeyDown(MyGeometry, InKeyEvent);
}

#undef LOCTEXT_NAMESPACE

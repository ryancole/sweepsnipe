// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SPauseMenu.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Online/SteamLobby.h"
#include "UI/MenuStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SweepSnipeMenu"

using namespace SweepSnipe;

void SPauseMenu::Construct(const FArguments& InArgs)
{
	Travel = InArgs._Travel;
	OnResume = InArgs._OnResume;
	OnLeave = InArgs._OnLeave;
	OnQuit = InArgs._OnQuit;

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
					SNew(STextBlock).Font(MenuStyle::Font(40)).ColorAndOpacity(MenuStyle::Text)
					.Text_Lambda([this]() { return bOnFriendsPage ? LOCTEXT("InviteTitle", "Invite a friend") : LOCTEXT("PauseTitle", "Menu"); })
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 20.f)
				[
					SNew(STextBlock).Font(MenuStyle::Font(14, false)).ColorAndOpacity(MenuStyle::Accent)
					.Text(Travel.IsValid() && !Travel->GetJoinCode().IsEmpty() ? FText::Format(LOCTEXT("Code", "Join code {0}"), FText::FromString(Travel->GetJoinCode())) : FText::GetEmpty())
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).MaxDesiredHeight(520.f)
					[
						// Long friend lists scroll; moving the focus with the keyboard scrolls along.
						SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll)
						+ SScrollBox::Slot()
						[
							SAssignNew(Rows, SVerticalBox)
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 22.f, 0.f, 0.f)
				[
					SNew(STextBlock).Text_Lambda([this]() { return Notice; }).Font(MenuStyle::Font(14, false)).ColorAndOpacity(MenuStyle::Dim).AutoWrapText(true)
				]
			]
		]
	];
	ShowMain();
}

void SPauseMenu::ClearPage()
{
	Rows->ClearChildren();
	FirstFocus.Reset();
	Notice = FText::GetEmpty();
}

void SPauseMenu::FocusFirst()
{
	if (const TSharedPtr<SWidget> Focus = FirstFocus.Pin())
	{
		// Nothing happens here before the menu is on screen; it then gets the focus and passes it on.
		FSlateApplication::Get().SetAllUserFocus(Focus, EFocusCause::SetDirectly);
	}
}

void SPauseMenu::AddButton(const FText& Label, const FText& Detail, FSimpleDelegate OnClicked)
{
	const TSharedRef<SMenuButton> Button = SNew(SMenuButton).Label(Label).Detail(Detail).OnClicked_Lambda([this, OnClicked]()
	{
		// The action can remove this button, or the whole menu.
		const TSharedRef<SWidget> KeepAlive = AsShared();
		const FSimpleDelegate Action = OnClicked;
		Action.ExecuteIfBound();
	});
	Rows->AddSlot().AutoHeight()[ Button ];
	if (!FirstFocus.IsValid())
	{
		FirstFocus = Button->GetFocusTarget();
	}
}

void SPauseMenu::ShowMain()
{
	bOnFriendsPage = false;
	ClearPage();
	AddButton(LOCTEXT("Resume", "Resume"), FText::GetEmpty(), OnResume);
	if (Travel.IsValid() && Travel->CanInvite())
	{
		AddButton(LOCTEXT("InviteFriend", "Invite a Steam friend"), FText::GetEmpty(), FSimpleDelegate::CreateSP(this, &SPauseMenu::ShowFriends));
	}
	if (Travel.IsValid() && !Travel->GetJoinCode().IsEmpty())
	{
		AddButton(LOCTEXT("CopyCode", "Copy join code"), FText::GetEmpty(), FSimpleDelegate::CreateSPLambda(this, [this]()
		{
			if (Travel.IsValid())
			{
				FPlatformApplicationMisc::ClipboardCopy(*Travel->GetJoinCode());
				Notice = LOCTEXT("Copied", "Join code copied.");
			}
		}));
	}
	AddButton(LOCTEXT("Leave", "Leave to main menu"), FText::GetEmpty(), OnLeave);
	AddButton(LOCTEXT("QuitGame", "Quit game"), FText::GetEmpty(), OnQuit);
	FocusFirst();
}

void SPauseMenu::ShowFriends()
{
	bOnFriendsPage = true;
	ClearPage();
	const TArray<FSteamFriend> Friends = Travel.IsValid() ? Travel->GetOnlineSteamFriends() : TArray<FSteamFriend>();
	AddButton(LOCTEXT("Back", "Back"), FText::GetEmpty(), FSimpleDelegate::CreateSP(this, &SPauseMenu::ShowMain));
	for (const FSteamFriend& Friend : Friends)
	{
		const FText Name = FText::FromString(Friend.Name);
		AddButton(Name, Friend.bInThisGame ? LOCTEXT("InGame", "In game") : FText::GetEmpty(), FSimpleDelegate::CreateSPLambda(this, [this, Name, Id = Friend.Id]()
		{
			Notice = FText::Format(Travel.IsValid() && Travel->InviteSteamFriend(Id) ? LOCTEXT("Invited", "Invited {0}.") : LOCTEXT("InviteFailed", "Steam couldn't invite {0}."), Name);
		}));
	}
	if (Friends.IsEmpty())
	{
		Notice = LOCTEXT("NoFriends", "None of your Steam friends are online. You can still send them the join code.");
	}
	FocusFirst();
}

FReply SPauseMenu::OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent)
{
	if (const TSharedPtr<SWidget> Focus = FirstFocus.Pin())
	{
		return FReply::Handled().SetUserFocus(Focus.ToSharedRef(), InFocusEvent.GetCause());
	}
	return FReply::Handled();
}

FReply SPauseMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape || InKeyEvent.GetKey() == EKeys::F10)
	{
		if (bOnFriendsPage)
		{
			ShowMain();
		}
		else
		{
			OnResume.ExecuteIfBound();
		}
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

#undef LOCTEXT_NAMESPACE

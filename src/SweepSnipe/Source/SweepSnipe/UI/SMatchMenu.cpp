// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SMatchMenu.h"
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

void SMatchMenu::Build(TWeakObjectPtr<USweepSnipeTravelSubsystem> InTravel, const FText& InTitle, float BackgroundOpacity, const TSharedRef<SWidget>& Header, FSimpleDelegate InOnLeave, FSimpleDelegate InOnQuit)
{
	Travel = InTravel;
	Title = InTitle;
	OnLeave = InOnLeave;
	OnQuit = InOnQuit;

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SImage).Image(MenuStyle::White()).ColorAndOpacity(MenuStyle::Background.CopyWithNewOpacity(BackgroundOpacity))
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(80.f, 0.f)
		[
			SNew(SBox).WidthOverride(460.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Font(MenuStyle::Font(40)).ColorAndOpacity(MenuStyle::Text)
					.Text_Lambda([this]() { return bOnFriendsPage ? LOCTEXT("InviteTitle", "Invite a friend") : Title; })
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 20.f)
				[
					SNew(STextBlock).Font(MenuStyle::Font(14, false)).ColorAndOpacity(MenuStyle::Accent)
					.Text(Travel.IsValid() && !Travel->GetJoinCode().IsEmpty() ? FText::Format(LOCTEXT("Code", "Join code {0}"), FText::FromString(Travel->GetJoinCode())) : FText::GetEmpty())
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).Visibility_Lambda([this]() { return bOnFriendsPage ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })
					[
						Header
					]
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

void SMatchMenu::ClearPage()
{
	Rows->ClearChildren();
	FirstFocus.Reset();
	Notice = FText::GetEmpty();
}

void SMatchMenu::FocusFirst()
{
	if (const TSharedPtr<SWidget> Focus = FirstFocus.Pin())
	{
		// Nothing happens here before the menu is on screen; it then gets the focus and passes it on.
		FSlateApplication::Get().SetAllUserFocus(Focus, EFocusCause::SetDirectly);
	}
}

void SMatchMenu::AddButton(const TAttribute<FText>& Label, const TAttribute<FText>& Detail, FSimpleDelegate OnClicked)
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

void SMatchMenu::ShowMain()
{
	bOnFriendsPage = false;
	ClearPage();
	AddMainRows();
	if (Travel.IsValid() && Travel->CanInvite())
	{
		AddButton(LOCTEXT("InviteFriend", "Invite a Steam friend"), FText::GetEmpty(), FSimpleDelegate::CreateSP(this, &SMatchMenu::ShowFriends));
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

void SMatchMenu::ShowFriends()
{
	bOnFriendsPage = true;
	ClearPage();
	const TArray<FSteamFriend> Friends = Travel.IsValid() ? Travel->GetOnlineSteamFriends() : TArray<FSteamFriend>();
	AddButton(LOCTEXT("Back", "Back"), FText::GetEmpty(), FSimpleDelegate::CreateSP(this, &SMatchMenu::ShowMain));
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

FReply SMatchMenu::OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent)
{
	if (const TSharedPtr<SWidget> Focus = FirstFocus.Pin())
	{
		return FReply::Handled().SetUserFocus(Focus.ToSharedRef(), InFocusEvent.GetCause());
	}
	return FReply::Handled();
}

FReply SMatchMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (bOnFriendsPage && (InKeyEvent.GetKey() == EKeys::Escape || InKeyEvent.GetKey() == EKeys::F10))
	{
		ShowMain();
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

#undef LOCTEXT_NAMESPACE

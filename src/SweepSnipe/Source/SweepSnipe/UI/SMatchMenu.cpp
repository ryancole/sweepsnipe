// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SMatchMenu.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "Engine/GameInstance.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Layout/WidgetPath.h"
#include "Online/SteamLobby.h"
#include "Online/VoiceChat.h"
#include "Player/SweepSnipeInput.h"
#include "Player/SweepSnipePlayerController.h"
#include "UI/MenuStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"

#define LOCTEXT_NAMESPACE "SweepSnipeMenu"

void SMatchMenu::Build(TWeakObjectPtr<USweepSnipeTravelSubsystem> InTravel, FSimpleDelegate InOnLeave, FSimpleDelegate InOnQuit, const TSharedRef<SWidget>& Layout)
{
	Travel = InTravel;
	OnLeave = InOnLeave;
	OnQuit = InOnQuit;
	ChildSlot[ Layout ];
	ShowMain();
}

TSharedRef<SWidget> SMatchMenu::MakeRows()
{
	return SNew(SBox).MaxDesiredHeight(520.f)
		[
			// Long friend lists scroll; moving the focus with the keyboard scrolls along.
			SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll)
			+ SScrollBox::Slot()
			[
				SAssignNew(Rows, SVerticalBox)
			]
		];
}

FText SMatchMenu::GetTitle(const FText& MainTitle) const
{
	return IsOnMainPage() ? MainTitle : PageTitle;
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

TSharedRef<SMenuButton> SMatchMenu::MakeButton(const TAttribute<FText>& Label, const TAttribute<FText>& Detail, FSimpleDelegate OnClicked) const
{
	return SNew(SMenuButton).Label(Label).Detail(Detail).OnClicked(OnClicked);
}

TSharedRef<SMenuButton> SMatchMenu::AddButton(const TAttribute<FText>& Label, const TAttribute<FText>& Detail, FSimpleDelegate OnClicked)
{
	const TSharedRef<SMenuButton> Button = MakeButton(Label, Detail, FSimpleDelegate::CreateLambda([this, OnClicked]()
	{
		// The action can remove this button, or the whole menu.
		const TSharedRef<SWidget> KeepAlive = AsShared();
		const FSimpleDelegate Action = OnClicked;
		Action.ExecuteIfBound();
	}));
	Rows->AddSlot().AutoHeight()[ Button ];
	if (!FirstFocus.IsValid())
	{
		FirstFocus = Button->GetFocusTarget();
	}
	return Button;
}

void SMatchMenu::ShowMain()
{
	PageTitle = FText::GetEmpty();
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
	AddButton(TAttribute<FText>::CreateLambda([]() { return FText::Format(LOCTEXT("VoiceChat", "Voice chat: {0}"), UVoiceChatSettings::GetModeText()); }), FText::GetEmpty(),
		FSimpleDelegate::CreateLambda([]()
		{
			const EVoiceMode Mode = UVoiceChatSettings::GetMode();
			UVoiceChatSettings::SetMode(Mode == EVoiceMode::OpenMic ? EVoiceMode::PushToTalk : Mode == EVoiceMode::PushToTalk ? EVoiceMode::Off : EVoiceMode::OpenMic);
		}));
	AddButton(LOCTEXT("Leave", "Leave to main menu"), FText::GetEmpty(), OnLeave);
	AddButton(LOCTEXT("QuitGame", "Quit game"), FText::GetEmpty(), OnQuit);
	FocusFirst();
}

void SMatchMenu::ShowPage(const FText& NewTitle, TFunctionRef<void()> AddRows)
{
	PageTitle = NewTitle;
	ClearPage();
	AddButton(LOCTEXT("Back", "Back"), FText::GetEmpty(), FSimpleDelegate::CreateSP(this, &SMatchMenu::ShowMain));
	AddRows();
	FocusFirst();
}

void SMatchMenu::ShowFriends()
{
	ShowPage(LOCTEXT("InviteTitle", "Invite a friend"), [this]()
	{
		const TArray<FSteamFriend> Friends = Travel.IsValid() ? Travel->GetOnlineSteamFriends() : TArray<FSteamFriend>();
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
	});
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
	if (!IsOnMainPage() && (InKeyEvent.GetKey() == EKeys::Escape || InKeyEvent.GetKey() == EKeys::F10))
	{
		ShowMain();
		return FReply::Handled();
	}
	if (InKeyEvent.GetKey() == USweepSnipeInput::TalkKey)
	{
		SetTalkKey(true);
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

FReply SMatchMenu::OnKeyUp(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == USweepSnipeInput::TalkKey)
	{
		SetTalkKey(false);
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyUp(MyGeometry, InKeyEvent);
}

void SMatchMenu::OnFocusChanging(const FWeakWidgetPath& PreviousFocusPath, const FWidgetPath& NewWidgetPath, const FFocusEvent& InFocusEvent)
{
	SCompoundWidget::OnFocusChanging(PreviousFocusPath, NewWidgetPath, InFocusEvent);
	if (!NewWidgetPath.ContainsWidget(this))
	{
		SetTalkKey(false); // The key may go up while another window has the focus.
	}
}

void SMatchMenu::SetTalkKey(bool bDown) const
{
	const UGameInstance* Game = Travel.IsValid() ? Travel->GetGameInstance() : nullptr;
	if (ASweepSnipePlayerController* Player = Game ? Cast<ASweepSnipePlayerController>(Game->GetFirstLocalPlayerController()) : nullptr)
	{
		Player->SetTalkKey(bDown);
	}
}

#undef LOCTEXT_NAMESPACE

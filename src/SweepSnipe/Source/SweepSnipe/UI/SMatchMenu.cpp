// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SMatchMenu.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "Engine/GameInstance.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Layout/WidgetPath.h"
#include "Online/SteamLobby.h"
#include "Player/KeyBinds.h"
#include "Player/SweepSnipePlayerController.h"
#include "UI/MenuStyle.h"
#include "UI/SettingsRows.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"

#define LOCTEXT_NAMESPACE "SweepSnipeMenu"

using namespace SweepSnipe;

void SMatchMenu::Build(TWeakObjectPtr<USweepSnipeTravelSubsystem> InTravel, FSimpleDelegate InOnLeave, const TSharedRef<SWidget>& Layout)
{
	Travel = InTravel;
	OnLeave = InOnLeave;
	ChildSlot[ Layout ];

	AddMainRows();
	// Steam's lobby can come after the menu.
	const TSharedRef<SMenuButton> Invite = SNew(SMenuButton).Look(EMenuButtonLook::Card).Label(LOCTEXT("InviteFriend", "Invite a Steam friend"))
		.IsCurrent_Lambda([this]() { return Side == ESide::Friends; })
		.Visibility_Lambda([this]() { return Travel.IsValid() && Travel->CanInvite() ? EVisibility::Visible : EVisibility::Collapsed; })
		.OnClicked(FSimpleDelegate::CreateSPLambda(this, [this]() { OpenSide(ESide::Friends); }));
	FriendsRow = Invite->GetFocusTarget();
	AddRow(Invite);
	AddRow(SNew(SMenuButton).Look(EMenuButtonLook::Card).Label(LOCTEXT("CopyCode", "Copy join code"))
		.Visibility_Lambda([this]() { return Travel.IsValid() && !Travel->GetJoinCode().IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
		.OnClicked(FSimpleDelegate::CreateSPLambda(this, [this]()
		{
			if (Travel.IsValid())
			{
				FPlatformApplicationMisc::ClipboardCopy(*Travel->GetJoinCode());
				Notice = LOCTEXT("Copied", "Join code copied.");
			}
		})));
	const TSharedRef<SMenuButton> Settings = SNew(SMenuButton).Look(EMenuButtonLook::Card).Label(LOCTEXT("Settings", "Settings"))
		.IsCurrent_Lambda([this]() { return Side == ESide::Settings; })
		.OnClicked(FSimpleDelegate::CreateSPLambda(this, [this]() { OpenSide(ESide::Settings); }));
	SettingsRow = Settings->GetFocusTarget();
	AddRow(Settings);
}

TSharedRef<SWidget> SMatchMenu::MakeRows()
{
	return SAssignNew(Rows, SVerticalBox);
}

TSharedRef<SWidget> SMatchMenu::MakeSideRows()
{
	return SNew(SBox).MaxDesiredHeight(740.f).Visibility_Lambda([this]() { return IsSideOpen() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
		[
			// Long friend lists scroll; moving the focus with the keyboard scrolls along.
			MenuStyle::MakePanel(SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll)
			+ SScrollBox::Slot()
			[
				SAssignNew(SideRows, SVerticalBox)
			])
		];
}

TSharedRef<SWidget> SMatchMenu::MakeExits()
{
	return SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(MenuStyle::Side, 0.f, 0.f, MenuStyle::Bottom)
		[
			SNew(SBox).MinDesiredWidth(150.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, MenuStyle::CardGap)
				[
					// Hidden rather than collapsed, to keep its place.
					SNew(SMenuButton).Look(EMenuButtonLook::Exit).Label(LOCTEXT("Back", "Back"))
					.Visibility_Lambda([this]() { return IsSideOpen() ? EVisibility::Visible : EVisibility::Hidden; })
					.OnClicked(FSimpleDelegate::CreateSPLambda(this, [this]() { CloseSide(); }))
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SMenuButton).Look(EMenuButtonLook::Exit).Label(LOCTEXT("Leave", "Leave to main menu"))
					.OnClicked(KeepingAlive(FSimpleDelegate::CreateSPLambda(this, [this]() { OnLeave.ExecuteIfBound(); })))
				]
			]
		];
}

FSimpleDelegate SMatchMenu::KeepingAlive(FSimpleDelegate OnClicked)
{
	return FSimpleDelegate::CreateLambda([this, OnClicked]()
	{
		const TSharedRef<SWidget> KeepAlive = AsShared();
		const FSimpleDelegate Action = OnClicked;
		Action.ExecuteIfBound();
	});
}

void SMatchMenu::AddRow(const TSharedRef<SMenuButton>& Row)
{
	// A hidden row's slot takes no room.
	Rows->AddSlot().AutoHeight()
	[
		SNew(SBox).Padding(0.f, 0.f, 0.f, MenuStyle::CardGap)
		.Visibility_Lambda([WeakRow = TWeakPtr<SWidget>(Row)]() { return WeakRow.IsValid() && WeakRow.Pin()->GetVisibility() != EVisibility::Collapsed ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
		[
			Row
		]
	];
	if (!FirstFocus.IsValid())
	{
		FirstFocus = Row->GetFocusTarget();
	}
}

TSharedPtr<SWidget> SMatchMenu::GetRowFocus() const
{
	return Side == ESide::Friends ? FriendsRow.Pin() : Side == ESide::Settings ? SettingsRow.Pin() : FirstFocus.Pin();
}

void SMatchMenu::OpenSide(ESide NewSide)
{
	Side = NewSide;
	SideRows->ClearChildren();
	FirstSide.Reset();
	Notice = FText::GetEmpty();
	switch (Side)
	{
	case ESide::Friends: AddFriends(); break;
	case ESide::Settings: AddSettings(); break;
	default: break;
	}
}

void SMatchMenu::CloseSide()
{
	// Before its rows go away, as one of them, or Back, may have the focus.
	if (const TSharedPtr<SWidget> Focus = GetRowFocus())
	{
		FSlateApplication::Get().SetAllUserFocus(Focus, EFocusCause::SetDirectly);
	}
	OpenSide(ESide::None);
}

void SMatchMenu::AddSideSection(const FText& Title)
{
	SideRows->AddSlot().AutoHeight()[ MenuStyle::Section(Title) ];
}

void SMatchMenu::AddSideRow(const TSharedRef<SMenuButton>& Row)
{
	SideRows->AddSlot().AutoHeight()[ Row ];
	if (!FirstSide.IsValid())
	{
		FirstSide = Row->GetFocusTarget();
	}
}

void SMatchMenu::AddFriends()
{
	AddSideSection(LOCTEXT("FriendsSection", "INVITE A FRIEND"));
	const TArray<FSteamFriend> Friends = Travel.IsValid() ? Travel->GetOnlineSteamFriends() : TArray<FSteamFriend>();
	for (const FSteamFriend& Friend : Friends)
	{
		const FText Name = FText::FromString(Friend.Name);
		AddSideRow(SNew(SMenuButton).Label(Name).Detail(Friend.bInThisGame ? LOCTEXT("InGame", "In game") : FText::GetEmpty()).IsCurrent(false)
			.OnClicked(FSimpleDelegate::CreateSPLambda(this, [this, Name, Id = Friend.Id]()
			{
				Notice = FText::Format(Travel.IsValid() && Travel->InviteSteamFriend(Id) ? LOCTEXT("Invited", "Invited {0}.") : LOCTEXT("InviteFailed", "Steam couldn't invite {0}."), Name);
			})));
	}
	if (Friends.IsEmpty())
	{
		Notice = LOCTEXT("NoFriends", "None of your Steam friends are online. You can still send them the join code.");
	}
}

void SMatchMenu::AddSettings()
{
	auto Add = [this](const FText& Title, const TArray<TSharedRef<SMenuButton>>& NewRows)
	{
		AddSideSection(Title);
		for (const TSharedRef<SMenuButton>& Row : NewRows)
		{
			AddSideRow(Row);
		}
	};
	Add(SettingsRows::MouseTitle(), SettingsRows::Mouse());
	Add(SettingsRows::SoundTitle(), SettingsRows::Sound());
	Add(SettingsRows::GraphicsTitle(), SettingsRows::Graphics());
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
	if (IsSideOpen() && (InKeyEvent.GetKey() == EKeys::Escape || InKeyEvent.GetKey() == EKeys::F10))
	{
		CloseSide();
		return FReply::Handled();
	}
	if (IsTalkKey(InKeyEvent.GetKey()))
	{
		SetTalkKey(true);
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

FReply SMatchMenu::OnKeyUp(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (IsTalkKey(InKeyEvent.GetKey()))
	{
		SetTalkKey(false);
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyUp(MyGeometry, InKeyEvent);
}

FReply SMatchMenu::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (IsTalkKey(MouseEvent.GetEffectingButton()))
	{
		SetTalkKey(true);
		return FReply::Handled().CaptureMouse(AsShared()); // To see it go up wherever that is.
	}
	return SCompoundWidget::OnMouseButtonDown(MyGeometry, MouseEvent);
}

FReply SMatchMenu::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (IsTalkKey(MouseEvent.GetEffectingButton()))
	{
		SetTalkKey(false);
		return FReply::Handled().ReleaseMouseCapture();
	}
	return SCompoundWidget::OnMouseButtonUp(MyGeometry, MouseEvent);
}

void SMatchMenu::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	SCompoundWidget::OnMouseCaptureLost(CaptureLostEvent);
	SetTalkKey(false);
}

bool SMatchMenu::IsTalkKey(const FKey& Key)
{
	return UKeyBinds::Get().GetKeys(EKeyBind::Talk).Contains(Key);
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

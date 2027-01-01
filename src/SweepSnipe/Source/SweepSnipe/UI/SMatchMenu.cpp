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

void SMatchMenu::Build(TWeakObjectPtr<USweepSnipeTravelSubsystem> InTravel, FSimpleDelegate InOnLeave, const TSharedRef<SWidget>& Layout)
{
	Travel = InTravel;
	OnLeave = InOnLeave;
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

TSharedRef<SWidget> SMatchMenu::MakeSettingRows()
{
	return SNew(SBox).MaxDesiredHeight(740.f)
		[
			SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll)
			+ SScrollBox::Slot()
			[
				SAssignNew(SettingRows, SVerticalBox)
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
	if (SettingRows.IsValid())
	{
		SettingRows->ClearChildren();
	}
	FirstSetting.Reset();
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

FSimpleDelegate SMatchMenu::KeepingAlive(FSimpleDelegate OnClicked)
{
	return FSimpleDelegate::CreateLambda([this, OnClicked]()
	{
		const TSharedRef<SWidget> KeepAlive = AsShared();
		const FSimpleDelegate Action = OnClicked;
		Action.ExecuteIfBound();
	});
}

TSharedRef<SMenuButton> SMatchMenu::AddRow(const TSharedRef<SMenuButton>& Row)
{
	Rows->AddSlot().AutoHeight()[ Row ];
	if (!FirstFocus.IsValid())
	{
		FirstFocus = Row->GetFocusTarget();
	}
	return Row;
}

TSharedRef<SMenuButton> SMatchMenu::AddButton(const TAttribute<FText>& Label, const TAttribute<FText>& Detail, FSimpleDelegate OnClicked)
{
	return AddRow(SNew(SMenuButton).Label(Label).Detail(Detail).OnClicked(KeepingAlive(OnClicked)));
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
	AddButton(LOCTEXT("Settings", "Settings"), FText::GetEmpty(), FSimpleDelegate::CreateSP(this, &SMatchMenu::ShowSettings));
	AddButton(LOCTEXT("Leave", "Leave to main menu"), FText::GetEmpty(), OnLeave);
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

void SMatchMenu::ShowSettings()
{
	using namespace SweepSnipe;
	ShowPage(LOCTEXT("SettingsTitle", "Settings"), [this]()
	{
		auto AddRows = [this](const FText& Title, const TArray<TSharedRef<SMenuButton>>& NewRows)
		{
			const bool bOwnColumn = SettingRows.IsValid();
			SVerticalBox& Column = bOwnColumn ? *SettingRows : *Rows;
			// The first is level with what's beside the column.
			Column.AddSlot().AutoHeight().Padding(20.f, bOwnColumn && !FirstSetting.IsValid() ? 0.f : 16.f, 0.f, 6.f)[ MenuStyle::Section(Title) ];
			for (const TSharedRef<SMenuButton>& Row : NewRows)
			{
				if (!bOwnColumn)
				{
					AddRow(Row);
					continue;
				}
				Column.AddSlot().AutoHeight()[ Row ];
				if (!FirstSetting.IsValid())
				{
					FirstSetting = Row->GetFocusTarget();
				}
			}
		};
		AddRows(SettingsRows::MouseTitle(), SettingsRows::Mouse());
		AddRows(SettingsRows::SoundTitle(), SettingsRows::Sound());
		AddRows(SettingsRows::GraphicsTitle(), SettingsRows::Graphics());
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

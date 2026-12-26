// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SMainMenu.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/ConfigCacheIni.h"
#include "Settings/SweepSnipeSettings.h"
#include "UI/MenuStyle.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SweepSnipeMenu"

using namespace SweepSnipe;

namespace
{
	// The last address joined, remembered per user.
	const TCHAR* ConfigSection = TEXT("SweepSnipe.Menu");
	const TCHAR* LastAddressKey = TEXT("LastJoinAddress");

	/** The practice page steps through none to this many. */
	constexpr int32 MaxPracticeBots = 4;
}

void SMainMenu::Construct(const FArguments& InArgs)
{
	PlayerController = InArgs._PlayerController;
	Travel = InArgs._Travel;

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(80.f, 0.f)
		[
			SNew(SBox).WidthOverride(460.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(LOCTEXT("Title", "SWEEP SNIPE")).Font(MenuStyle::Font(52)).ColorAndOpacity(MenuStyle::Text)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 26.f)
				[
					SNew(STextBlock).Text_Lambda([this]() { return Heading; }).Font(MenuStyle::Font(16, false)).ColorAndOpacity(MenuStyle::Accent)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SAssignNew(Rows, SVerticalBox)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 22.f, 0.f, 0.f)
				[
					SNew(STextBlock).Text(this, &SMainMenu::GetMessage).Font(MenuStyle::Font(14, false)).ColorAndOpacity(MenuStyle::Error).AutoWrapText(true)
				]
			]
		]
	];

	ShowPage(EPage::Root);
}

FText SMainMenu::GetMessage() const
{
	if (Travel.IsValid() && !Travel->IsLoading())
	{
		// Why a match ended or a join failed. Steam ones can fail without leaving the menu.
		const FText Failure = Travel->TakeFailureMessage();
		if (!Failure.IsEmpty())
		{
			Message = Failure;
		}
	}
	return Message;
}

bool SMainMenu::IsHostingOnSteam() const
{
	return bPreferSteam && Travel.IsValid() && Travel->IsSteamAvailable();
}

void SMainMenu::ShowPage(EPage NewPage)
{
	Page = NewPage;
	Message = FText::GetEmpty();
	Rows->ClearChildren();
	AddressBox.Reset();
	FirstFocus.Reset();

	switch (Page)
	{
	case EPage::Root:
		Heading = LOCTEXT("RootHeading", "One rifle. One duel.");
		AddButton(LOCTEXT("Practice", "Practice"), LOCTEXT("PracticeDetail", "The shooting range"), [this]() { ShowPage(EPage::Practice); });
		AddButton(LOCTEXT("PlayBot", "Duel a bot"), LOCTEXT("PlayBotDetail", "Pick a map and a difficulty"), [this]() { ShowPage(EPage::Bot); });
		AddButton(LOCTEXT("Host", "Host a duel"), LOCTEXT("HostDetail", "Pick a map and wait for an opponent"), [this]() { ShowPage(EPage::Host); });
		AddButton(LOCTEXT("Join", "Join a duel"), LOCTEXT("JoinDetail", "With a join code or an address"), [this]() { ShowPage(EPage::Join); });
		AddButton(LOCTEXT("Quit", "Quit"), FText::GetEmpty(), [this]() { Quit(); });
		break;

	case EPage::Practice:
		Heading = LOCTEXT("PracticeHeading", "Practice");
		AddMapButtons(false, [this](const FSoftObjectPath& Map) { Travel->PlayOffline(Map, { PracticeBots, BotDifficulty }); });
		AddButton(
			TAttribute<FText>::CreateLambda([this]() { return PracticeBots > 0 ? FText::Format(LOCTEXT("PracticeBots", "Bots: {0}"), PracticeBots) : LOCTEXT("NoPracticeBots", "Bots: none"); }),
			LOCTEXT("PracticeBotsDetail", "Opponents who shoot back"),
			[this]() { PracticeBots = (PracticeBots + 1) % (MaxPracticeBots + 1); });
		AddDifficultyButton();
		break;

	case EPage::Bot:
		Heading = LOCTEXT("BotHeading", "Duel a bot");
		AddMapButtons(true, [this](const FSoftObjectPath& Map) { Travel->PlayOffline(Map, { 1, BotDifficulty }); });
		AddDifficultyButton();
		break;

	case EPage::Host:
		Heading = LOCTEXT("HostHeading", "Host a duel");
		AddMapButtons(true, [this](const FSoftObjectPath& Map) { Travel->Host(Map, IsHostingOnSteam(), { bBotWhileWaiting ? 1 : 0, BotDifficulty }); });
		AddButton(
			TAttribute<FText>::CreateLambda([this]() { return IsHostingOnSteam() ? LOCTEXT("OnSteam", "Open to: Steam") : LOCTEXT("OnNetwork", "Open to: local network"); }),
			TAttribute<FText>::CreateLambda([this]()
			{
				return IsHostingOnSteam() ? LOCTEXT("OnSteamDetail", "Invite friends or share a join code")
					: Travel.IsValid() && Travel->IsSteamAvailable() ? LOCTEXT("OnNetworkDetail", "Opponents connect to your address")
					: LOCTEXT("NoSteamDetail", "Start Steam to invite friends");
			}),
			[this]() { bPreferSteam = !IsHostingOnSteam(); });
		AddButton(
			TAttribute<FText>::CreateLambda([this]() { return bBotWhileWaiting ? LOCTEXT("BotWhileWaiting", "While waiting: duel a bot") : LOCTEXT("AloneWhileWaiting", "While waiting: warm up alone"); }),
			LOCTEXT("WhileWaitingDetail", "A bot leaves when your opponent joins"),
			[this]() { bBotWhileWaiting = !bBotWhileWaiting; });
		break;

	case EPage::Join:
	{
		Heading = LOCTEXT("JoinHeading", "Join a duel");
		FString LastAddress;
		GConfig->GetString(ConfigSection, LastAddressKey, LastAddress, GGameUserSettingsIni);
		Rows->AddSlot().AutoHeight().Padding(20.f, 0.f, 0.f, 12.f)
		[
			SAssignNew(AddressBox, SEditableTextBox)
			.Text(FText::FromString(LastAddress))
			.HintText(LOCTEXT("AddressHint", "Join code or address"))
			.Font(MenuStyle::Font(18, false))
			.Padding(FMargin(12.f, 8.f))
			.SelectAllTextWhenFocused(true)
			.ClearKeyboardFocusOnCommit(false) // Escape has to reach the menu while joining.
			.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Commit)
			{
				if (Commit == ETextCommit::OnEnter)
				{
					JoinTyped();
				}
			})
		];
		FirstFocus = AddressBox;
		AddButton(LOCTEXT("Connect", "Connect"), FText::GetEmpty(), [this]() { JoinTyped(); });
		break;
	}
	}

	if (Page != EPage::Root)
	{
		AddButton(LOCTEXT("Back", "Back"), FText::GetEmpty(), [this]() { ShowPage(EPage::Root); });
	}
	if (const TSharedPtr<SWidget> Focus = FirstFocus.Pin())
	{
		// Nothing happens here before the menu is on screen; it then gets the focus and passes it on.
		FSlateApplication::Get().SetAllUserFocus(Focus, EFocusCause::SetDirectly);
	}
}

TSharedRef<SMenuButton> SMainMenu::AddButton(const TAttribute<FText>& Label, const TAttribute<FText>& Detail, TFunction<void()> Action)
{
	const TSharedRef<SMenuButton> Button = SNew(SMenuButton).Label(Label).Detail(Detail).OnClicked_Lambda([this, Action = MoveTemp(Action)]()
	{
		if (Travel.IsValid() && !Travel->IsLoading())
		{
			// Actions can rebuild the page this button is on.
			const TSharedRef<SWidget> KeepAlive = AsShared();
			const TFunction<void()> LocalAction = Action;
			LocalAction();
		}
	});
	Rows->AddSlot().AutoHeight()[ Button ];
	if (!FirstFocus.IsValid())
	{
		FirstFocus = Button->GetFocusTarget();
	}
	return Button;
}

void SMainMenu::AddMapButtons(bool bDuel, TFunction<void(const FSoftObjectPath&)> Action)
{
	for (const FPlayableMap& Map : USweepSnipeSettings::Get().Maps)
	{
		if (Map.bDuel == bDuel)
		{
			AddButton(Map.DisplayName, Map.Description, [Action, Path = Map.Map]() { Action(Path); });
		}
	}
}

void SMainMenu::AddDifficultyButton()
{
	AddButton(
		TAttribute<FText>::CreateLambda([this]()
		{
			switch (BotDifficulty)
			{
			case EBotDifficulty::Easy: return LOCTEXT("Easy", "Difficulty: easy");
			case EBotDifficulty::Hard: return LOCTEXT("Hard", "Difficulty: hard");
			default: return LOCTEXT("Normal", "Difficulty: normal");
			}
		}),
		FText::GetEmpty(),
		[this]() { BotDifficulty = EBotDifficulty((int32(BotDifficulty) + 1) % (int32(EBotDifficulty::Hard) + 1)); });
}

void SMainMenu::JoinTyped()
{
	if (!Travel.IsValid() || Travel->IsLoading() || !AddressBox.IsValid())
	{
		return;
	}
	const FString Address = AddressBox->GetText().ToString().TrimStartAndEnd();
	Message = FText::GetEmpty();
	if (Travel->Join(Address, Message))
	{
		GConfig->SetString(ConfigSection, LastAddressKey, *Address, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

void SMainMenu::Quit()
{
	UKismetSystemLibrary::QuitGame(PlayerController.Get(), PlayerController.Get(), EQuitPreference::Quit, false);
}

FReply SMainMenu::OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent)
{
	if (const TSharedPtr<SWidget> Focus = FirstFocus.Pin())
	{
		return FReply::Handled().SetUserFocus(Focus.ToSharedRef(), InFocusEvent.GetCause());
	}
	return FReply::Handled();
}

FReply SMainMenu::OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (Travel.IsValid() && Travel->IsLoading())
	{
		// The loading screen covers the menu; the only thing to do is give up on a join.
		if (InKeyEvent.GetKey() == EKeys::Escape)
		{
			Travel->CancelJoin();
		}
		return FReply::Handled();
	}
	if (InKeyEvent.GetKey() == EKeys::Escape && Page != EPage::Root)
	{
		ShowPage(EPage::Root);
		return FReply::Handled();
	}
	return SCompoundWidget::OnPreviewKeyDown(MyGeometry, InKeyEvent);
}

#undef LOCTEXT_NAMESPACE

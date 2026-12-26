// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SMainMenu.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/ConfigCacheIni.h"
#include "Settings/SweepSnipeSettings.h"
#include "UI/MenuStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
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
		AddButton(LOCTEXT("Host", "Host a duel"), LOCTEXT("HostDetail", "Pick a map and wait for an opponent"), [this]() { ShowPage(EPage::Host); });
		AddButton(LOCTEXT("Join", "Join a duel"), LOCTEXT("JoinDetail", "With a join code or an address"), [this]() { ShowPage(EPage::Join); });
		AddButton(LOCTEXT("Quit", "Quit"), FText::GetEmpty(), [this]() { Quit(); });
		break;

	case EPage::Host:
		Heading = LOCTEXT("HostHeading", "Host a duel");
		AddSection(LOCTEXT("MapSection", "CHOOSE A MAP TO START"));
		AddMapButtons([this](const FSoftObjectPath& Map) { Travel->Host(Map, IsHostingOnSteam(), { bBotWhileWaiting ? 1 : 0, BotDifficulty }); });
		AddSection(LOCTEXT("SettingsSection", "MATCH SETTINGS"));
		AddSetting(
			LOCTEXT("OpenTo", "Open to"),
			TAttribute<FText>::CreateLambda([this]()
			{
				return IsHostingOnSteam() ? LOCTEXT("OnSteamDetail", "Invite friends or share a join code")
					: Travel.IsValid() && Travel->IsSteamAvailable() ? LOCTEXT("OnNetworkDetail", "Opponents connect to your address")
					: LOCTEXT("NoSteamDetail", "Start Steam to invite friends");
			}),
			TAttribute<FText>::CreateLambda([this]() { return IsHostingOnSteam() ? LOCTEXT("OnSteam", "Steam") : LOCTEXT("OnNetwork", "Local network"); }),
			[this]() { bPreferSteam = !IsHostingOnSteam(); });
		AddSetting(
			LOCTEXT("WhileWaiting", "While waiting"),
			LOCTEXT("WhileWaitingDetail", "Until your opponent joins"),
			TAttribute<FText>::CreateLambda([this]() { return bBotWhileWaiting ? LOCTEXT("BotWhileWaiting", "Duel a bot") : LOCTEXT("AloneWhileWaiting", "Warm up alone"); }),
			[this]() { bBotWhileWaiting = !bBotWhileWaiting; });
		AddSetting(
			LOCTEXT("BotDifficulty", "Bot difficulty"),
			FText::GetEmpty(),
			TAttribute<FText>::CreateLambda([this]()
			{
				switch (BotDifficulty)
				{
				case EBotDifficulty::Easy: return LOCTEXT("Easy", "Easy");
				case EBotDifficulty::Hard: return LOCTEXT("Hard", "Hard");
				default: return LOCTEXT("Normal", "Normal");
				}
			}),
			[this]() { BotDifficulty = EBotDifficulty((int32(BotDifficulty) + 1) % (int32(EBotDifficulty::Hard) + 1)); })
			->SetEnabled(TAttribute<bool>::CreateLambda([this]() { return bBotWhileWaiting; }));
		Rows->AddSlot().AutoHeight()[ SNew(SSpacer).Size(FVector2D(0.f, 18.f)) ];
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
	return AddRow(SNew(SMenuButton).Label(Label).Detail(Detail).OnClicked(WhenIdle(MoveTemp(Action))));
}

TSharedRef<SMenuButton> SMainMenu::AddSetting(const FText& Label, const TAttribute<FText>& Detail, const TAttribute<FText>& Value, TFunction<void()> Action)
{
	return AddRow(SNew(SMenuButton).Label(Label).Detail(Detail).Value(Value).OnClicked(WhenIdle(MoveTemp(Action))));
}

TSharedRef<SMenuButton> SMainMenu::AddRow(const TSharedRef<SMenuButton>& Row)
{
	Rows->AddSlot().AutoHeight()[ Row ];
	if (!FirstFocus.IsValid())
	{
		FirstFocus = Row->GetFocusTarget();
	}
	return Row;
}

FSimpleDelegate SMainMenu::WhenIdle(TFunction<void()> Action)
{
	return FSimpleDelegate::CreateLambda([this, Action = MoveTemp(Action)]()
	{
		if (Travel.IsValid() && !Travel->IsLoading())
		{
			// Actions can rebuild the page this button is on.
			const TSharedRef<SWidget> KeepAlive = AsShared();
			const TFunction<void()> LocalAction = Action;
			LocalAction();
		}
	});
}

void SMainMenu::AddSection(const FText& Title)
{
	// Lines up with the rows' text; the first section follows the page heading closely.
	Rows->AddSlot().AutoHeight().Padding(20.f, Rows->NumSlots() > 0 ? 26.f : 0.f, 0.f, 6.f)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Text(Title).Font(MenuStyle::Font(11)).ColorAndOpacity(MenuStyle::Dim)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[
			SNew(SBox).HeightOverride(2.f) // Thinner ones can vanish when the UI is scaled down.
			[
				SNew(SImage).Image(MenuStyle::White()).ColorAndOpacity(MenuStyle::Dim.CopyWithNewOpacity(0.5f))
			]
		]
	];
}

void SMainMenu::AddMapButtons(TFunction<void(const FSoftObjectPath&)> Action)
{
	for (const FPlayableMap& Map : USweepSnipeSettings::Get().Maps)
	{
		AddButton(Map.DisplayName, Map.Description, [Action, Path = Map.Map]() { Action(Path); });
	}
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

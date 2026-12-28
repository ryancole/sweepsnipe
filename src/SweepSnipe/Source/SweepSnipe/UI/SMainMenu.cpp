// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SMainMenu.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/ConfigCacheIni.h"
#include "Online/VoiceChat.h"
#include "Player/KeyBinds.h"
#include "Settings/SweepSnipeSettings.h"
#include "Types/NavigationMetaData.h"
#include "UI/MenuStyle.h"
#include "UI/StatsTable.h"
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
		+ SOverlay::Slot()
		[
			SNew(SBox).Visibility_Lambda([this]() { return Page == EPage::Settings ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			[
				MenuStyle::SideFade()
			]
		]
		+ SOverlay::Slot().VAlign(VAlign_Center).Padding(80.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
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
			// As in the lobby.
			+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(40.f, 16.f, 0.f, 0.f)
			[
				SNew(SBox).WidthOverride(460.f)
				[
					SAssignNew(SideRows, SVerticalBox)
				]
			]
		]
	];

	// Rows of the two columns aren't level, so the arrow keys wouldn't find the other one by themselves.
	const TSharedRef<FNavigationMetaData> ToSettings = MakeShared<FNavigationMetaData>();
	ToSettings->SetNavigationCustom(EUINavigation::Right, EUINavigationRule::Custom, FNavigationDelegate::CreateLambda([this](EUINavigation) { return Page == EPage::Settings ? FirstFocus.Pin() : nullptr; }));
	Rows->AddMetadata(ToSettings);
	const TSharedRef<FNavigationMetaData> FromSettings = MakeShared<FNavigationMetaData>();
	FromSettings->SetNavigationCustom(EUINavigation::Left, EUINavigationRule::Custom, FNavigationDelegate::CreateLambda([this](EUINavigation) { return FirstButton.Pin(); }));
	SideRows->AddMetadata(FromSettings);

	ShowPage(EPage::Root);
}

FText SMainMenu::GetMessage() const
{
	if (Travel.IsValid() && !Travel->IsLoading())
	{
		// Why a match ended or a join failed. Some fail without leaving the menu.
		const FText Failure = Travel->TakeFailureMessage();
		if (!Failure.IsEmpty())
		{
			Message = Failure;
		}
	}
	return Message;
}

void SMainMenu::ShowPage(EPage NewPage)
{
	Page = NewPage;
	Message = FText::GetEmpty();
	if (Page != EPage::Stats)
	{
		StatsService.Cancel();
	}
	Rows->ClearChildren();
	SideRows->ClearChildren();
	AddTo = Rows;
	AddressBox.Reset();
	FirstFocus.Reset();
	FirstButton.Reset();
	Binding.Reset();

	switch (Page)
	{
	case EPage::Root:
		Heading = LOCTEXT("RootHeading", "One rifle. One duel.");
		AddButton(LOCTEXT("Host", "Host a duel"), LOCTEXT("HostDetail", "Pick a map and share the join code"), [this]() { ShowPage(EPage::Host); });
		AddButton(LOCTEXT("Join", "Join a duel"), LOCTEXT("JoinDetail", "With a join code"), [this]() { ShowPage(EPage::Join); });
		AddButton(LOCTEXT("Stats", "Your stats"), LOCTEXT("StatsDetail", "From duels against other players"), [this]() { LoadStats(); });
		AddButton(LOCTEXT("Settings", "Settings"), LOCTEXT("SettingsDetail", "Voice chat and key binds"), [this]() { ShowPage(EPage::Settings); });
		AddButton(LOCTEXT("Quit", "Quit"), FText::GetEmpty(), [this]() { Quit(); });
		break;

	case EPage::Host:
		Heading = LOCTEXT("HostHeading", "Host a duel");
		AddSection(LOCTEXT("MapSection", "CHOOSE A MAP TO START"));
		AddMapButtons([this](const FSoftObjectPath& Map) { Travel->Host(Map, { bBotWhileWaiting ? 1 : 0, BotDifficulty }); });
		AddSection(LOCTEXT("SettingsSection", "MATCH SETTINGS"));
		AddSetting(
			LOCTEXT("WhileWaiting", "While waiting"),
			LOCTEXT("WhileWaitingDetail", "Until your opponent joins"),
			TAttribute<FText>::CreateLambda([this]() { return bBotWhileWaiting ? LOCTEXT("BotWhileWaiting", "Duel a bot") : LOCTEXT("LobbyWhileWaiting", "Wait in the lobby"); }),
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
			.HintText(LOCTEXT("AddressHint", "Join code"))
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

	case EPage::Stats:
		Heading = LOCTEXT("StatsHeading", "Your stats");
		if (Stats && Stats->Matches > 0)
		{
			Rows->AddSlot().AutoHeight().Padding(20.f, 0.f, 0.f, 18.f)[ StatsTable::Make(*Stats) ];
		}
		else if (Stats || StatsService.IsBusy())
		{
			Rows->AddSlot().AutoHeight().Padding(20.f, 0.f, 0.f, 18.f)
			[
				SNew(STextBlock).Text(Stats ? LOCTEXT("NoStats", "No matches yet. Finish a duel against another player and it shows up here. Bots don't count.") : LOCTEXT("LoadingStats", "Loading. This can take a minute."))
				.Font(MenuStyle::Font(16, false)).ColorAndOpacity(MenuStyle::Text).AutoWrapText(true)
			];
		}
		else
		{
			AddButton(LOCTEXT("TryAgain", "Try again"), FText::GetEmpty(), [this]() { LoadStats(); });
		}
		break;

	case EPage::Settings:
		Heading = LOCTEXT("SettingsHeading", "Settings");
		AddTo = SideRows;
		AddSection(LOCTEXT("VoiceSection", "VOICE"));
		AddSetting(
			LOCTEXT("VoiceChat", "Voice chat"),
			LOCTEXT("VoiceChatDetail", "In every lobby and match"),
			TAttribute<FText>::CreateStatic(&UVoiceChatSettings::GetModeText),
			[]()
			{
				const EVoiceMode Mode = UVoiceChatSettings::GetMode();
				UVoiceChatSettings::SetMode(Mode == EVoiceMode::OpenMic ? EVoiceMode::PushToTalk : Mode == EVoiceMode::PushToTalk ? EVoiceMode::Off : EVoiceMode::OpenMic);
			});
		AddSection(LOCTEXT("KeyBindsSection", "KEY BINDS"));
		AddKeyBinds();
		AddTo = Rows;
		AddButton(LOCTEXT("ResetKeys", "Reset key binds"), FText::GetEmpty(), [this]()
		{
			Binding.Reset();
			Message = FText::GetEmpty();
			UKeyBinds::Get().ResetToDefaults();
			UKeyBinds::Get().SaveConfig();
		});
		break;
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
	AddTo->AddSlot().AutoHeight()[ Row ];
	if (!FirstFocus.IsValid())
	{
		FirstFocus = Row->GetFocusTarget();
	}
	if (AddTo == Rows && !FirstButton.IsValid())
	{
		FirstButton = Row->GetFocusTarget();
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
	AddTo->AddSlot().AutoHeight().Padding(20.f, AddTo->NumSlots() > 0 ? 26.f : 0.f, 0.f, 6.f)
	[
		MenuStyle::Section(Title)
	];
}

void SMainMenu::AddMapButtons(TFunction<void(const FSoftObjectPath&)> Action)
{
	for (const FPlayableMap& Map : USweepSnipeSettings::Get().Maps)
	{
		AddButton(Map.DisplayName, Map.Description, [Action, Path = Map.Map]() { Action(Path); });
	}
}

void SMainMenu::AddKeyBinds()
{
	for (int32 Index = 0; Index < int32(EKeyBind::Count); ++Index)
	{
		const EKeyBind Action = EKeyBind(Index);
		AddSetting(
			UKeyBinds::GetLabel(Action),
			FText::GetEmpty(),
			TAttribute<FText>::CreateLambda([this, Action]() { return Binding == Action ? LOCTEXT("PressKey", "Press a key") : UKeyBinds::Get().GetKeysText(Action); }),
			[this, Action]()
			{
				Binding = Action;
				Message = FText::GetEmpty();
			});
	}
}

void SMainMenu::BindKey(const FKey& Key)
{
	if (Key == EKeys::Escape)
	{
		Message = FText::GetEmpty();
	}
	else if (UKeyBinds::CanBind(Key))
	{
		Message = FText::GetEmpty();
		UKeyBinds::Get().SetKey(*Binding, Key);
		UKeyBinds::Get().SaveConfig();
	}
	else
	{
		Message = FText::Format(LOCTEXT("CantBind", "{0} can't be used. Press another key, or Escape to keep the old one."), Key.GetDisplayName());
		return;
	}
	Binding.Reset();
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

void SMainMenu::LoadStats()
{
	Stats.Reset();
	StatsService.Get([this](const FText& Error, const FPlayerStats& NewStats)
	{
		if (Error.IsEmpty())
		{
			Stats = NewStats;
		}
		ShowPage(EPage::Stats);
		Message = Error;
	});
	ShowPage(EPage::Stats);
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
		// The loading screen covers the menu; the only thing to do is give up on hosting or joining.
		if (InKeyEvent.GetKey() == EKeys::Escape)
		{
			Travel->CancelJoin();
		}
		return FReply::Handled();
	}
	if (Binding)
	{
		if (!InKeyEvent.IsRepeat())
		{
			BindKey(InKeyEvent.GetKey());
			LastBound = InKeyEvent.GetKey();
		}
		return FReply::Handled();
	}
	if (InKeyEvent.IsRepeat() && InKeyEvent.GetKey() == LastBound)
	{
		return FReply::Handled(); // Still held from binding it; it would work the menu.
	}
	LastBound = EKeys::Invalid;
	if (InKeyEvent.GetKey() == EKeys::Escape && Page != EPage::Root)
	{
		ShowPage(EPage::Root);
		return FReply::Handled();
	}
	return SCompoundWidget::OnPreviewKeyDown(MyGeometry, InKeyEvent);
}

FReply SMainMenu::OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (Binding)
	{
		BindKey(MouseEvent.GetEffectingButton());
		return FReply::Handled();
	}
	return SCompoundWidget::OnPreviewMouseButtonDown(MyGeometry, MouseEvent);
}

FReply SMainMenu::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (Binding && MouseEvent.GetWheelDelta() != 0.f)
	{
		BindKey(MouseEvent.GetWheelDelta() > 0.f ? EKeys::MouseScrollUp : EKeys::MouseScrollDown);
		return FReply::Handled();
	}
	return SCompoundWidget::OnMouseWheel(MyGeometry, MouseEvent);
}

#undef LOCTEXT_NAMESPACE

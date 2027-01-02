// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SMainMenu.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/ConfigCacheIni.h"
#include "Online/SteamLobby.h"
#include "Player/KeyBinds.h"
#include "Replay/ReplayDownloads.h"
#include "Settings/SweepSnipeSettings.h"
#include "UI/LeaderboardTable.h"
#include "UI/MatchHistory.h"
#include "UI/MenuStyle.h"
#include "UI/SettingsRows.h"
#include "UI/SProfileButton.h"
#include "UI/SSettingsButton.h"
#include "UI/SGlobe.h"
#include "UI/SJoinCodeBox.h"
#include "UI/StatsTable.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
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
	// The player's rating when the match service last said, and who and when that was.
	const TCHAR* RatingKey = TEXT("LastRating");
	const TCHAR* RatingNameKey = TEXT("LastRatingName");
	const TCHAR* RatingTimeKey = TEXT("LastRatingTime");
}

void SMainMenu::Construct(const FArguments& InArgs)
{
	PlayerController = InArgs._PlayerController;
	Travel = InArgs._Travel;
	PlayerName = FSteamLobby::GetPlayerName();

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SAssignNew(Globe, SGlobe).IsShown_Lambda([this]() { return Page == EPage::Searching; })
		]
		+ SOverlay::Slot()
		[
			SNew(SBox).Visibility_Lambda([this]() { return HasSide() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
			[
				MenuStyle::LeftFade()
			]
		]
		+ SOverlay::Slot()
		[
			SNew(SBox).Visibility_Lambda([this]() { return HasSide() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			[
				MenuStyle::SideFade()
			]
		]
		+ SOverlay::Slot().VAlign(VAlign_Top).Padding(80.f, MenuStyle::Top, 80.f, 0.f)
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
						// As high without a heading, for the rows to stay where they are.
						SNew(SBox).HeightOverride(26.f)
						[
							SNew(STextBlock).Text_Lambda([this]() { return Heading; }).Font(MenuStyle::Font(16, false)).ColorAndOpacity(MenuStyle::Accent)
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SAssignNew(Rows, SVerticalBox)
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
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, 60.f, 80.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SAssignNew(ProfileButton, SProfileButton).Name(FText::FromString(PlayerName))
				.Rating_Lambda([this]() { return Rating; })
				.IsCurrent_Lambda([this]() { return Page == EPage::Stats || Page == EPage::History || Page == EPage::Clips || Page == EPage::Clip; })
				.OnClicked(WhenIdle([this]() { LoadStats(); }))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(MenuStyle::TopButtonGap, 0.f, 0.f, 0.f)
			[
				SNew(SSettingsButton)
				.IsCurrent_Lambda([this]() { return Page == EPage::Settings; })
				.OnClicked(WhenIdle([this]() { Tab = ESettingsTab::Controls; ShowPage(EPage::Settings); }))
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(80.f, 40.f)
		[
			// Its license asks for this wherever its data is used.
			SNew(STextBlock).Text(LOCTEXT("PlacesCredit", "IP geolocation by DB-IP (db-ip.com)")).Font(MenuStyle::Font(11, false)).ColorAndOpacity(MenuStyle::Text)
			.Visibility_Lambda([this]() { return Page == EPage::Searching && bHasDots ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		]
		+ SOverlay::Slot()
		[
			MenuStyle::Info({
				{ TAttribute<FText>::CreateSPLambda(this, [this]() { return PageInfo; }) },
				{ TAttribute<FText>::CreateSP(this, &SMainMenu::GetMessage), MenuStyle::Error },
				{ TAttribute<FText>::CreateSP(this, &SMainMenu::GetSearchText), MenuStyle::Accent },
			})
		]
	];

	MenuStyle::LinkColumn(Rows.ToSharedRef(), EUINavigation::Right, [this]() { return FirstSetting.IsValid() ? FirstSetting.Pin() : ProfileButton->GetFocusTarget().ToSharedPtr(); });
	MenuStyle::LinkColumn(SideRows.ToSharedRef(), EUINavigation::Left, [this]() { return FirstButton.Pin(); });
	MenuStyle::LinkColumn(ProfileButton.ToSharedRef(), EUINavigation::Left, [this]() { return FirstButton.Pin(); });

	LoadRating();

	if (GetReplays() && GetReplays()->TakeReturning())
	{
		GetReplays()->IsClip() ? LoadClips() : LoadHistory();
	}
	else
	{
		ShowPage(EPage::Root);
	}
}

UReplayDownloads* SMainMenu::GetReplays() const
{
	return Travel.IsValid() ? Travel->GetGameInstance()->GetSubsystem<UReplayDownloads>() : nullptr;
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
	PageInfo = FText::GetEmpty();
	if (Page != EPage::Stats && Page != EPage::Leaderboard && Page != EPage::History && Page != EPage::Clips)
	{
		StatsService.Cancel();
	}
	if (GetReplays())
	{
		GetReplays()->Cancel();
	}
	Rows->ClearChildren();
	SideRows->ClearChildren();
	AddTo = Rows;
	AddressBox.Reset();
	FirstFocus.Reset();
	FirstButton.Reset();
	FirstSetting.Reset();
	Binding.Reset();

	switch (Page)
	{
	case EPage::Root:
		Heading = FText::GetEmpty();
		AddButton(LOCTEXT("Matchmaking", "Matchmaking"),
			TAttribute<FText>::CreateLambda([this]() { return IsSearching() ? LOCTEXT("MatchmakingSearching", "Searching. Open to stop") : LOCTEXT("MatchmakingDetail", "Rated duels and the leaderboard"); }),
			[this]() { ShowPage(EPage::Matchmaking); });
		AddButton(LOCTEXT("CustomGames", "Custom games"), LOCTEXT("CustomGamesDetail", "Unrated, with people you invite"), [this]() { ShowPage(EPage::CustomGames); });
		AddButton(LOCTEXT("Quit", "Quit"), FText::GetEmpty(), [this]() { Quit(); });
		break;

	case EPage::Matchmaking:
		AddMatchmakingRows();
		break;

	case EPage::Searching:
		if (!bAskedForDots)
		{
			bAskedForDots = true;
			DotsService.GetDots([this](const FText& Error, const FGlobeDots& New)
			{
				bAskedForDots = Error.IsEmpty(); // The globe does without them, until next time.
				bHasDots = !New.Dots.IsEmpty();
				Globe->SetDots(New.Dots);
			});
		}
		Heading = LOCTEXT("MatchmakingHeading", "Matchmaking");
		// On a panel of its own: the fade other pages have at the right would hide the globe.
		SideRows->AddSlot().AutoHeight().Padding(20.f, 0.f, 0.f, 0.f)
		[
			SNew(SBorder).BorderImage(MenuStyle::White()).BorderBackgroundColor(MenuStyle::Background.CopyWithNewOpacity(0.6f)).Padding(FMargin(20.f, 14.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(this, &SMainMenu::GetSearchStatus).Font(MenuStyle::Font(16)).ColorAndOpacity(MenuStyle::Text)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(this, &SMainMenu::GetSearchTime).Font(MenuStyle::Font(44, false)).ColorAndOpacity(MenuStyle::Accent)
				]
			]
		];
		AddButton(LOCTEXT("StopSearch", "Stop searching"), FText::GetEmpty(), [this]()
		{
			Travel->StopSearch();
			ShowPage(EPage::Matchmaking);
		});
		break;

	case EPage::CustomGames:
		Heading = LOCTEXT("CustomGamesHeading", "Custom games");
		AddButton(LOCTEXT("Host", "Host a game"), LOCTEXT("HostDetail", "Pick a map and share the join code"), [this]() { ShowPage(EPage::Host); });
		AddButton(LOCTEXT("Join", "Join a game"), LOCTEXT("JoinDetail", "With the join code from the host"), [this]() { ShowPage(EPage::Join); });
		break;

	case EPage::Host:
		Heading = LOCTEXT("HostHeading", "Host a custom game");
		AddTo = SideRows;
		AddSection(LOCTEXT("MapSection", "CHOOSE A MAP TO START"));
		AddMapButtons([this](const FSoftObjectPath& Map) { Travel->Host(Map); });
		AddTo = Rows;
		break;

	case EPage::Join:
	{
		Heading = LOCTEXT("JoinHeading", "Join a custom game");
		FString LastAddress;
		GConfig->GetString(ConfigSection, LastAddressKey, LastAddress, GGameUserSettingsIni);
		AddTo = SideRows;
		AddSection(LOCTEXT("CodeSection", "JOIN CODE"));
		SideRows->AddSlot().AutoHeight().Padding(20.f, 6.f, 0.f, 10.f)
		[
			SAssignNew(AddressBox, SJoinCodeBox).Code(LastAddress).OnEnter(FSimpleDelegate::CreateLambda([this]() { JoinTyped(); }))
		];
		SideRows->AddSlot().AutoHeight().Padding(20.f, 0.f, 0.f, 14.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("CodeHelp", "8 letters and numbers, such as 7K3M-Q2XP, shown in the host's lobby. Ask the host for it: it isn't a Steam friend code.\n\nInvited on Steam? Accept the invite there, and you won't need a code."))
			.Font(MenuStyle::Font(14, false)).ColorAndOpacity(MenuStyle::Text).AutoWrapText(true)
		];
		FirstFocus = AddressBox;
		FirstSetting = AddressBox;
		AddButton(LOCTEXT("Connect", "Connect"), FText::GetEmpty(), [this]() { JoinTyped(); });
		AddTo = Rows;
		break;
	}

	case EPage::Stats:
		AddProfileTabs();
		if (Stats && Stats->Matches > 0)
		{
			SideRows->AddSlot().AutoHeight().Padding(20.f, 0.f, 0.f, 0.f)[ StatsTable::Make(*Stats) ];
		}
		else if (Stats || StatsService.IsBusy())
		{
			PageInfo = Stats ? LOCTEXT("NoStats", "No matches yet. Finish one against other players and it shows up here.") : LOCTEXT("LoadingStats", "Loading. This can take a minute.");
		}
		else
		{
			AddButton(LOCTEXT("TryAgain", "Try again"), FText::GetEmpty(), [this]() { LoadStats(); });
		}
		break;

	case EPage::History:
		AddProfileTabs();
		if (History && !History->Matches.IsEmpty())
		{
			AddMatches();
		}
		else if (History || StatsService.IsBusy())
		{
			PageInfo = History ? LOCTEXT("NoHistory", "No matches yet. Finish one against other players and it shows up here.") : LOCTEXT("LoadingHistory", "Loading. This can take a minute.");
		}
		else
		{
			AddButton(LOCTEXT("TryAgain", "Try again"), FText::GetEmpty(), [this]() { LoadHistory(); });
		}
		break;

	case EPage::Clips:
		AddProfileTabs();
		if (Clips && !Clips->Clips.IsEmpty())
		{
			AddClips();
		}
		else if (Clips || StatsService.IsBusy())
		{
			PageInfo = Clips ? LOCTEXT("NoClips", "No clips yet. Watch one of your past matches and press G for a highlight, then K to save it.") : LOCTEXT("LoadingClips", "Loading. This can take a minute.");
		}
		else
		{
			AddButton(LOCTEXT("TryAgain", "Try again"), FText::GetEmpty(), [this]() { LoadClips(); });
		}
		break;

	case EPage::Clip:
		Heading = MatchHistory::Title(Chosen);
		AddButton(LOCTEXT("WatchClip", "Watch"), MatchHistory::Detail(Chosen, FDateTime::UtcNow()), [this]() { WatchClip(); });
		AddButton(LOCTEXT("DeleteClip", "Delete this clip"), LOCTEXT("DeleteDetail", "This can't be undone"), [this]() { DeleteClip(); });
		break;

	case EPage::Leaderboard:
		AddMatchmakingRows();
		if (Leaderboard && !Leaderboard->Top.IsEmpty())
		{
			SideRows->AddSlot().AutoHeight().Padding(20.f, 0.f, 0.f, 0.f)[ LeaderboardTable::Make(*Leaderboard) ];
		}
		else if (Leaderboard || StatsService.IsBusy())
		{
			PageInfo = Leaderboard ? LOCTEXT("NoLeaderboard", "Nobody has a place yet. Finish a duel from matchmaking to be the first.") : LOCTEXT("LoadingLeaderboard", "Loading. This can take a minute.");
		}
		else
		{
			AddButton(LOCTEXT("TryAgain", "Try again"), FText::GetEmpty(), [this]() { LoadLeaderboard(); });
		}
		break;

	case EPage::Settings:
		Heading = LOCTEXT("SettingsHeading", "Settings");
		AddTab(ESettingsTab::Controls, LOCTEXT("Controls", "Controls"), LOCTEXT("ControlsDetail", "Mouse and key binds"));
		AddTab(ESettingsTab::Sound, LOCTEXT("Sound", "Sound"), LOCTEXT("SoundDetail", "Volume and voice chat"));
		AddTab(ESettingsTab::Graphics, LOCTEXT("Graphics", "Graphics"), LOCTEXT("GraphicsDetail", "Quality and display"));
		AddTo = SideRows;
		switch (Tab)
		{
		case ESettingsTab::Controls:
			AddRows(SettingsRows::MouseTitle(), SettingsRows::Mouse());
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
		case ESettingsTab::Sound:
			AddRows(SettingsRows::SoundTitle(), SettingsRows::Sound());
			break;
		case ESettingsTab::Graphics:
			AddRows(SettingsRows::GraphicsTitle(), SettingsRows::Graphics());
			break;
		}
		AddTo = Rows;
		break;
	}

	if (Page != EPage::Root)
	{
		AddButton(LOCTEXT("Back", "Back"), Page == EPage::Searching ? LOCTEXT("BackSearching", "The search goes on") : FText::GetEmpty(), [this]() { GoBack(); });
	}
	if (const TSharedPtr<SWidget> Focus = FirstFocus.Pin())
	{
		// Nothing happens here before the menu is on screen; it then gets the focus and passes it on.
		FSlateApplication::Get().SetAllUserFocus(Focus, EFocusCause::SetDirectly);
	}
}

bool SMainMenu::HasSide() const
{
	return Page != EPage::Root && Page != EPage::Matchmaking && Page != EPage::Searching && Page != EPage::CustomGames && Page != EPage::Clip;
}

SMainMenu::EPage SMainMenu::GetPageAbove() const
{
	switch (Page)
	{
	case EPage::Host:
	case EPage::Join: return EPage::CustomGames;
	case EPage::Clip: return EPage::Clips;
	case EPage::Searching: return EPage::Matchmaking;
	default: return EPage::Root;
	}
}

void SMainMenu::GoBack()
{
	ShowPage(GetPageAbove());
}

bool SMainMenu::IsSearching() const
{
	return Travel.IsValid() && Travel->IsSearching();
}

void SMainMenu::AddMatchmakingRows()
{
	Heading = LOCTEXT("MatchmakingHeading", "Matchmaking");
	AddButton(
		TAttribute<FText>::CreateLambda([this]() { return IsSearching() ? LOCTEXT("Searching", "Searching") : LOCTEXT("Find", "Find a match"); }),
		TAttribute<FText>::CreateLambda([this]() { return IsSearching() ? LOCTEXT("SearchingDetail", "Open to see how it's going, or to stop") : LOCTEXT("FindDetail", "Against someone near your level"); }),
		[this]()
		{
			if (!IsSearching())
			{
				Travel->FindOpponent();
			}
			ShowPage(EPage::Searching);
		});
	const TSharedRef<SMenuButton> Button = AddButton(LOCTEXT("Leaderboard", "Leaderboard"), LOCTEXT("LeaderboardDetail", "Your place among all players"), [this]() { LoadLeaderboard(); });
	if (Page == EPage::Leaderboard)
	{
		FirstFocus = Button->GetFocusTarget();
	}
}

void SMainMenu::AddProfileTabs()
{
	Heading = LOCTEXT("ProfileHeading", "Profile");
	auto Add = [this](EPage TabPage, const FText& Label, const FText& Detail, TFunction<void()> Load)
	{
		const TSharedRef<SMenuButton> Button = AddButton(Label, Detail, MoveTemp(Load));
		if (Page == TabPage)
		{
			FirstFocus = Button->GetFocusTarget();
		}
	};
	Add(EPage::Stats, LOCTEXT("Stats", "Stats"), LOCTEXT("StatsDetail", "From matches against other players"), [this]() { LoadStats(); });
	Add(EPage::History, LOCTEXT("History", "Past matches"), LOCTEXT("HistoryDetail", "Watch your last matches again"), [this]() { LoadHistory(); });
	Add(EPage::Clips, LOCTEXT("Clips", "Clips"), LOCTEXT("ClipsDetail", "Saved while watching a match"), [this]() { LoadClips(); });
}

void SMainMenu::AddTab(ESettingsTab NewTab, const FText& Label, const FText& Detail)
{
	const TSharedRef<SMenuButton> Button = AddButton(Label, Detail, [this, NewTab]()
	{
		Tab = NewTab;
		ShowPage(EPage::Settings);
	});
	if (Tab == NewTab)
	{
		FirstFocus = Button->GetFocusTarget();
	}
}

void SMainMenu::AddRows(const FText& Title, const TArray<TSharedRef<SMenuButton>>& NewRows)
{
	AddSection(Title);
	for (const TSharedRef<SMenuButton>& Row : NewRows)
	{
		AddRow(Row);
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
	TWeakPtr<SWidget>& FirstInColumn = AddTo == Rows ? FirstButton : FirstSetting;
	if (!FirstInColumn.IsValid())
	{
		FirstInColumn = Row->GetFocusTarget();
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

template <typename T>
void SMainMenu::Refresh(EPage ItsPage, TOptional<T>& Shown, const FText& Error, const T& New)
{
	const bool bChanged = Error.IsEmpty() ? Shown != New : !Shown;
	if (Error.IsEmpty())
	{
		Shown = New;
	}
	if (bChanged)
	{
		ShowPage(ItsPage);
	}
	if (!Error.IsEmpty())
	{
		Message = Error;
	}
}

void SMainMenu::LoadStats()
{
	StatsService.Get([this](const FText& Error, const FPlayerStats& NewStats)
	{
		if (Error.IsEmpty())
		{
			KeepRating(NewStats.Rating);
		}
		Refresh(EPage::Stats, Stats, Error, NewStats);
	});
	ShowPage(EPage::Stats);
}

void SMainMenu::LoadRating()
{
	FString Name, Time;
	int64 Known = 0;
	FDateTime KnownAt(0);
	if (GConfig->GetInt64(ConfigSection, RatingKey, Known, GGameUserSettingsIni) && GConfig->GetString(ConfigSection, RatingNameKey, Name, GGameUserSettingsIni)
		&& Name.Equals(PlayerName, ESearchCase::CaseSensitive))
	{
		Rating = Known;
		GConfig->GetString(ConfigSection, RatingTimeKey, Time, GGameUserSettingsIni);
		FDateTime::Parse(Time, KnownAt);
	}
	// Asking can wake the service's database, which is only free for so many hours a month. After a match it's awake, and the
	// rating may be new. When the game has only just started, the one from before will do for a day.
	static bool bOpenedBefore = false;
	if (bOpenedBefore || FDateTime::UtcNow() - KnownAt > FTimespan::FromDays(1))
	{
		ProfileService.Get([this](const FText& Error, const FPlayerStats& New)
		{
			if (Error.IsEmpty())
			{
				KeepRating(New.Rating);
				if (Page != EPage::Stats)
				{
					Stats = New; // There at once when they go to their profile.
				}
			}
		});
	}
	bOpenedBefore = true;
}

void SMainMenu::KeepRating(int64 NewRating)
{
	Rating = NewRating;
	GConfig->SetString(ConfigSection, RatingKey, *LexToString(NewRating), GGameUserSettingsIni);
	GConfig->SetString(ConfigSection, RatingNameKey, *PlayerName, GGameUserSettingsIni);
	GConfig->SetString(ConfigSection, RatingTimeKey, *FDateTime::UtcNow().ToString(), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void SMainMenu::LoadLeaderboard()
{
	StatsService.GetLeaderboard([this](const FText& Error, const FLeaderboard& NewLeaderboard) { Refresh(EPage::Leaderboard, Leaderboard, Error, NewLeaderboard); });
	ShowPage(EPage::Leaderboard);
}

void SMainMenu::LoadHistory()
{
	StatsService.GetHistory([this](const FText& Error, const FMatchHistory& NewHistory) { Refresh(EPage::History, History, Error, NewHistory); });
	ShowPage(EPage::History);
}

void SMainMenu::BeginList(const FText& Title)
{
	AddTo = SideRows;
	AddSection(Title);
	TSharedPtr<SVerticalBox> List;
	SideRows->AddSlot().AutoHeight()
	[
		SNew(SBox).MaxDesiredHeight(560.f)
		[
			// Moving the focus with the keyboard scrolls along.
			SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll)
			+ SScrollBox::Slot().Padding(0.f, 0.f, 12.f, 0.f)
			[
				SAssignNew(List, SVerticalBox)
			]
		]
	];
	AddTo = List;
}

void SMainMenu::AddMatches()
{
	BeginList(LOCTEXT("MatchesSection", "PAST MATCHES"));
	const FDateTime Now = FDateTime::UtcNow();
	for (const FPastMatch& Match : History->Matches)
	{
		AddSetting(MatchHistory::Title(Match), MatchHistory::Detail(Match, Now), MatchHistory::Replay(Match.ReplayVersion), [this, Match]() { Watch(Match); });
	}
	AddTo = Rows;
}

void SMainMenu::Watch(const FPastMatch& Match)
{
	Message = MatchHistory::WhyNot(Match.ReplayVersion);
	UReplayDownloads* Replays = GetReplays();
	if (!Message.IsEmpty() || !Replays)
	{
		return;
	}
	Travel->StopSearch(); // An opponent mustn't cut the replay short.
	StatsService.Cancel(); // Nor new matches in the list.
	PageInfo = LOCTEXT("Opening", "Getting the replay.");
	Replays->Open(Match.Id, Match.Slot, WhenOpened());
}

TFunction<void(const FText& Error)> SMainMenu::WhenOpened()
{
	return [WeakThis = TWeakPtr<SMainMenu>(SharedThis(this))](const FText& Error)
	{
		const TSharedPtr<SMainMenu> This = WeakThis.Pin();
		if (This && !Error.IsEmpty())
		{
			This->PageInfo = FText::GetEmpty();
			This->Message = Error;
		}
	};
}

void SMainMenu::LoadClips()
{
	StatsService.GetClips([this](const FText& Error, const FSavedClips& NewClips) { ShowClips(Error, NewClips); });
	ShowPage(EPage::Clips);
}

void SMainMenu::ShowClips(const FText& Error, const FSavedClips& NewClips)
{
	Refresh(EPage::Clips, Clips, Error, NewClips);
}

void SMainMenu::AddClips()
{
	BeginList(LOCTEXT("ClipsSection", "CLIPS"));
	const FDateTime Now = FDateTime::UtcNow();
	for (const FSavedClip& Clip : Clips->Clips)
	{
		AddSetting(MatchHistory::Title(Clip), MatchHistory::Detail(Clip, Now), MatchHistory::Replay(Clip.ReplayVersion), [this, Clip]()
		{
			Chosen = Clip;
			ShowPage(EPage::Clip);
		});
	}
	AddTo = Rows;
}

void SMainMenu::WatchClip()
{
	Message = MatchHistory::WhyNot(Chosen.ReplayVersion);
	UReplayDownloads* Replays = GetReplays();
	if (!Message.IsEmpty() || !Replays)
	{
		return;
	}
	Travel->StopSearch();
	PageInfo = LOCTEXT("Opening", "Getting the replay.");
	Replays->Open(Chosen.Clip, WhenOpened());
}

void SMainMenu::DeleteClip()
{
	// Whatever comes of it, the page of all of them shows it.
	Clips.Reset();
	StatsService.DeleteClip(Chosen.Clip.Id, [this](const FText& Error, const FSavedClips& NewClips) { ShowClips(Error, NewClips); });
	ShowPage(EPage::Clips);
}

FText SMainMenu::GetSearchText() const
{
	if (!IsSearching() || Page == EPage::Searching)
	{
		return FText::GetEmpty();
	}
	return FText::Format(LOCTEXT("SearchText", "{0}, {1}"), GetSearchStatus(), GetSearchTime());
}

FText SMainMenu::GetSearchStatus() const
{
	switch (IsSearching() ? Travel->GetSearchStatus() : ESearchStatus::Searching)
	{
	case ESearchStatus::Starting: return LOCTEXT("SearchStarting", "Opponent found. Starting a server");
	case ESearchStatus::Full: return LOCTEXT("SearchFull", "Opponent found. Waiting for a free server");
	default: return LOCTEXT("SearchLooking", "Looking for an opponent");
	}
}

FText SMainMenu::GetSearchTime() const
{
	const int32 Seconds = IsSearching() ? FMath::FloorToInt32(Travel->GetSearchSeconds()) : 0;
	return FText::FromString(FString::Printf(TEXT("%d:%02d"), Seconds / 60, Seconds % 60));
}

void SMainMenu::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (Page == EPage::Searching && !IsSearching() && Travel.IsValid() && !Travel->IsLoading())
	{
		// It failed, or the player gave up on joining the match it found.
		const FText Why = GetMessage();
		ShowPage(EPage::Matchmaking);
		Message = Why;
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
		GoBack();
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

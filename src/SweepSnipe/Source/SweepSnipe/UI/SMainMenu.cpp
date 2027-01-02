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
#include "UI/HudStyle.h"
#include "UI/LeaderboardTable.h"
#include "UI/MatchHistory.h"
#include "UI/MenuStyle.h"
#include "UI/SettingsRows.h"
#include "UI/SProfileButton.h"
#include "UI/SSettingsButton.h"
#include "UI/SGlobe.h"
#include "UI/SJoinCodeBox.h"
#include "UI/StatsTable.h"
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

	const TSharedRef<SWidget> Sections = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, MenuStyle::TopButtonGap, 0.f)
		[
			SAssignNew(MatchmakingButton, SMenuButton).Look(EMenuButtonLook::Tab).Label(LOCTEXT("Matchmaking", "Matchmaking")).IsCurrent(IsIn(ESection::Matchmaking))
			.OnClicked(WhenIdle([this]() { ShowPage(EPage::Matchmaking); }))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SAssignNew(CustomGamesButton, SMenuButton).Look(EMenuButtonLook::Tab).Label(LOCTEXT("CustomGames", "Custom games")).IsCurrent(IsIn(ESection::CustomGames))
			.OnClicked(WhenIdle([this]() { ShowPage(EPage::CustomGames); }))
		]
		+ SHorizontalBox::Slot().FillWidth(1.f)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SAssignNew(ProfileButton, SProfileButton).Name(FText::FromString(PlayerName))
			.Rating_Lambda([this]() { return Rating; })
			.IsCurrent(IsIn(ESection::Profile))
			.OnClicked(WhenIdle([this]() { LoadStats(); }))
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(MenuStyle::TopButtonGap, 0.f, 0.f, 0.f)
		[
			SAssignNew(SettingsButton, SSettingsButton)
			.IsCurrent(IsIn(ESection::Settings))
			.OnClicked(WhenIdle([this]() { ShowPage(EPage::Controls); }))
		];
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
		+ SOverlay::Slot().VAlign(VAlign_Top).Padding(MenuStyle::Side, MenuStyle::Top, MenuStyle::Side, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(MenuStyle::CardWidth)
				[
					SAssignNew(Rows, SVerticalBox)
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(40.f, 0.f, 0.f, 0.f)
			[
				SNew(SBox).WidthOverride(MenuStyle::ColumnWidth)
				.Visibility_Lambda([this]() { return SideRows->NumSlots() > 0 ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
				[
					MenuStyle::MakePanel(SAssignNew(SideRows, SVerticalBox))
				]
			]
		]
		+ SOverlay::Slot()[ MenuStyle::TopBar(Sections) ]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(MenuStyle::Side, 0.f, 0.f, MenuStyle::Bottom)
		[
			SNew(SBox).MinDesiredWidth(150.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, MenuStyle::CardGap)
				[
					SNew(SMenuButton).Look(EMenuButtonLook::Exit).Label(LOCTEXT("Back", "Back")).OnClicked(WhenIdle([this]() { GoBack(); }))
					.Visibility_Lambda([this]() { return Page == EPage::Matchmaking ? EVisibility::Hidden : EVisibility::Visible; })
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SMenuButton).Look(EMenuButtonLook::Exit).Label(LOCTEXT("Quit", "Quit")).OnClicked(WhenIdle([this]() { Quit(); }))
				]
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

	MenuStyle::LinkColumn(Rows.ToSharedRef(), EUINavigation::Right, [this]() { return FirstSetting.Pin(); });
	MenuStyle::LinkColumn(SideRows.ToSharedRef(), EUINavigation::Left, [this]() { return GetPageFocus(); });
	MenuStyle::LinkColumn(Sections, EUINavigation::Down, [this]() { return GetPageFocus(); });

	LoadRating();

	if (GetReplays() && GetReplays()->TakeReturning())
	{
		GetReplays()->IsClip() ? LoadClips() : LoadHistory();
	}
	else
	{
		ShowPage(EPage::Matchmaking);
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
	LastPage = Page;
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
	AddressBox.Reset();
	FirstFocus.Reset();
	FirstButton.Reset();
	FirstSetting.Reset();
	PageButton.Reset();
	Binding.Reset();
	OpenClip.Reset();

	AddTo = Rows;
	AddPageButtons();
	AddTo = SideRows;
	AddPage();

	if (const TSharedPtr<SWidget> Focus = FirstFocus.Pin())
	{
		// Nothing happens here before the menu is on screen; it then gets the focus and passes it on.
		FSlateApplication::Get().SetAllUserFocus(Focus, EFocusCause::SetDirectly);
	}
}

void SMainMenu::AddPageButtons()
{
	switch (GetSection(Page))
	{
	case ESection::Matchmaking:
		AddPageButton(EPage::Searching,
			TAttribute<FText>::CreateLambda([this]() { return IsSearching() ? LOCTEXT("Searching", "Searching") : LOCTEXT("Find", "Find a match"); }),
			TAttribute<FText>::CreateLambda([this]()
			{
				return !IsSearching() ? LOCTEXT("FindDetail", "Against someone near your level")
					: Page == EPage::Searching ? LOCTEXT("SearchingOpen", "It goes on while you look around") : LOCTEXT("SearchingDetail", "Open to see how it's going, or to stop");
			}),
			[this]()
			{
				if (!IsSearching())
				{
					Travel->FindOpponent();
				}
				ShowPage(EPage::Searching);
			});
		AddPageButton(EPage::Leaderboard, LOCTEXT("Leaderboard", "Leaderboard"), LOCTEXT("LeaderboardDetail", "Your place among all players"), [this]() { LoadLeaderboard(); });
		break;

	case ESection::CustomGames:
		AddPageButton(EPage::Host, LOCTEXT("Host", "Host a game"), LOCTEXT("HostDetail", "Pick a map and share the join code"), [this]() { ShowPage(EPage::Host); });
		AddPageButton(EPage::Join, LOCTEXT("Join", "Join a game"), LOCTEXT("JoinDetail", "With the join code from the host"), [this]() { ShowPage(EPage::Join); });
		break;

	case ESection::Profile:
		AddPageButton(EPage::Stats, LOCTEXT("Stats", "Stats"), LOCTEXT("StatsDetail", "From matches against other players"), [this]() { LoadStats(); });
		AddPageButton(EPage::History, LOCTEXT("History", "Past matches"), LOCTEXT("HistoryDetail", "Watch your last matches again"), [this]() { LoadHistory(); });
		AddPageButton(EPage::Clips, LOCTEXT("Clips", "Clips"), LOCTEXT("ClipsDetail", "Saved while watching a match"), [this]() { LoadClips(); });
		break;

	case ESection::Settings:
		AddPageButton(EPage::Controls, LOCTEXT("Controls", "Controls"), LOCTEXT("ControlsDetail", "Mouse and key binds"), [this]() { ShowPage(EPage::Controls); });
		AddPageButton(EPage::Sound, LOCTEXT("Sound", "Sound"), LOCTEXT("SoundDetail", "Volume and voice chat"), [this]() { ShowPage(EPage::Sound); });
		AddPageButton(EPage::Graphics, LOCTEXT("Graphics", "Graphics"), LOCTEXT("GraphicsDetail", "Quality and display"), [this]() { ShowPage(EPage::Graphics); });
		break;
	}
}

void SMainMenu::AddPageButton(EPage Opens, const TAttribute<FText>& Label, const TAttribute<FText>& Detail, TFunction<void()> Action)
{
	TAttribute<FText> Call, CallDetail;
	const bool bMain = Opens == EPage::Searching;
	if (bMain)
	{
		Call = TAttribute<FText>::CreateLambda([this]() { return IsSearching() ? GetSearchTime() : LOCTEXT("Search", "Search"); });
		CallDetail = LOCTEXT("RatedDuel", "Rated duel");
	}
	const TSharedRef<SMenuButton> Button = AddRow(SNew(SMenuButton).Look(EMenuButtonLook::Card).Label(Label).Detail(Detail).IsCurrent(Page == Opens)
		.Picture(bMain ? HudStyle::Picture("FindMatch") : nullptr).Call(Call).CallDetail(CallDetail).OnClicked(WhenIdle(MoveTemp(Action))));
	if (Rows->NumSlots() == 1)
	{
		// The sections aren't straight above, so Slate might not find them by itself.
		MenuStyle::LinkColumn(Button, EUINavigation::Up, [this]() { return GetSectionFocus(); });
	}
	const bool bNoneOpen = Page == EPage::Matchmaking || Page == EPage::CustomGames;
	if (Page == Opens || (bNoneOpen && LastPage == Opens))
	{
		FirstFocus = Button->GetFocusTarget();
		PageButton = Button->GetFocusTarget();
	}
}

void SMainMenu::AddPage()
{
	switch (Page)
	{
	case EPage::Matchmaking:
	case EPage::CustomGames:
		break;

	case EPage::Searching:
		AddSearch();
		break;

	case EPage::Host:
		AddSection(LOCTEXT("MapSection", "CHOOSE A MAP TO START"));
		AddMapButtons([this](const FSoftObjectPath& Map) { Travel->Host(Map); });
		break;

	case EPage::Join:
	{
		FString LastAddress;
		GConfig->GetString(ConfigSection, LastAddressKey, LastAddress, GGameUserSettingsIni);
		AddSection(LOCTEXT("CodeSection", "JOIN CODE"));
		SideRows->AddSlot().AutoHeight().Padding(MenuStyle::RowPadding, 16.f, MenuStyle::RowPadding, 12.f)
		[
			SAssignNew(AddressBox, SJoinCodeBox).Code(LastAddress).OnEnter(FSimpleDelegate::CreateLambda([this]() { JoinTyped(); }))
		];
		SideRows->AddSlot().AutoHeight().Padding(MenuStyle::RowPadding, 0.f, MenuStyle::RowPadding, 14.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("CodeHelp", "8 letters and numbers, such as 7K3M-Q2XP, shown in the host's lobby. Ask the host for it: it isn't a Steam friend code.\n\nInvited on Steam? Accept the invite there, and you won't need a code."))
			.Font(MenuStyle::Font(14, false)).ColorAndOpacity(MenuStyle::Text).AutoWrapText(true)
		];
		FirstFocus = AddressBox;
		FirstSetting = AddressBox;
		AddButton(LOCTEXT("Connect", "Connect"), FText::GetEmpty(), [this]() { JoinTyped(); });
		break;
	}

	case EPage::Stats:
		if (Stats && Stats->Matches > 0)
		{
			SideRows->AddSlot().AutoHeight()[ StatsTable::Make(*Stats) ];
		}
		else if (Stats || StatsService.IsBusy())
		{
			PageInfo = Stats ? LOCTEXT("NoStats", "No matches yet. Finish one against other players and it shows up here.") : LOCTEXT("LoadingStats", "Loading. This can take a minute.");
		}
		else
		{
			AddTryAgain([this]() { LoadStats(); });
		}
		break;

	case EPage::History:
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
			AddTryAgain([this]() { LoadHistory(); });
		}
		break;

	case EPage::Clips:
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
			AddTryAgain([this]() { LoadClips(); });
		}
		break;

	case EPage::Leaderboard:
		if (Leaderboard && !Leaderboard->Top.IsEmpty())
		{
			SideRows->AddSlot().AutoHeight()[ LeaderboardTable::Make(*Leaderboard) ];
		}
		else if (Leaderboard || StatsService.IsBusy())
		{
			PageInfo = Leaderboard ? LOCTEXT("NoLeaderboard", "Nobody has a place yet. Finish a duel from matchmaking to be the first.") : LOCTEXT("LoadingLeaderboard", "Loading. This can take a minute.");
		}
		else
		{
			AddTryAgain([this]() { LoadLeaderboard(); });
		}
		break;

	case EPage::Controls:
		AddRows(SettingsRows::MouseTitle(), SettingsRows::Mouse());
		AddSection(LOCTEXT("KeyBindsSection", "KEY BINDS"));
		AddKeyBinds();
		AddSetting(LOCTEXT("ResetKeys", "Reset key binds"), FText::GetEmpty(), FText::GetEmpty(), [this]()
		{
			Binding.Reset();
			Message = FText::GetEmpty();
			UKeyBinds::Get().ResetToDefaults();
			UKeyBinds::Get().SaveConfig();
		});
		break;

	case EPage::Sound:
		AddRows(SettingsRows::SoundTitle(), SettingsRows::Sound());
		break;

	case EPage::Graphics:
		AddRows(SettingsRows::GraphicsTitle(), SettingsRows::Graphics());
		break;
	}
}

void SMainMenu::AddSearch()
{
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
	const TSharedRef<SMenuButton> Stop = SNew(SMenuButton).Label(LOCTEXT("StopSearch", "Stop searching")).OnClicked(WhenIdle([this]()
	{
		Travel->StopSearch();
		ShowPage(EPage::Matchmaking);
	}));
	FirstSetting = Stop->GetFocusTarget();
	AddSection(LOCTEXT("SearchSection", "SEARCH"));
	SideRows->AddSlot().AutoHeight().Padding(MenuStyle::RowPadding, 14.f, MenuStyle::RowPadding, 0.f)
	[
		SNew(STextBlock).Text(this, &SMainMenu::GetSearchStatus).Font(MenuStyle::Font(16)).ColorAndOpacity(MenuStyle::Text)
	];
	SideRows->AddSlot().AutoHeight().Padding(MenuStyle::RowPadding, 0.f, MenuStyle::RowPadding, 8.f)
	[
		SNew(STextBlock).Text(this, &SMainMenu::GetSearchTime).Font(MenuStyle::Font(44, false)).ColorAndOpacity(MenuStyle::Accent)
	];
	SideRows->AddSlot().AutoHeight()[ Stop ];
}

void SMainMenu::AddTryAgain(TFunction<void()> Load)
{
	AddButton(LOCTEXT("TryAgain", "Try again"), FText::GetEmpty(), MoveTemp(Load));
}

bool SMainMenu::HasSide() const
{
	return Page != EPage::Matchmaking && Page != EPage::Searching && Page != EPage::CustomGames;
}

SMainMenu::ESection SMainMenu::GetSection(EPage OfPage)
{
	switch (OfPage)
	{
	case EPage::CustomGames:
	case EPage::Host:
	case EPage::Join: return ESection::CustomGames;
	case EPage::Stats:
	case EPage::History:
	case EPage::Clips: return ESection::Profile;
	case EPage::Controls:
	case EPage::Sound:
	case EPage::Graphics: return ESection::Settings;
	default: return ESection::Matchmaking;
	}
}

TAttribute<bool> SMainMenu::IsIn(ESection Section) const
{
	return TAttribute<bool>::CreateLambda([this, Section]() { return GetSection(Page) == Section; });
}

TSharedPtr<SWidget> SMainMenu::GetSectionFocus() const
{
	switch (GetSection(Page))
	{
	case ESection::CustomGames: return CustomGamesButton->GetFocusTarget();
	case ESection::Profile: return ProfileButton->GetFocusTarget();
	case ESection::Settings: return SettingsButton->GetFocusTarget();
	default: return MatchmakingButton->GetFocusTarget();
	}
}

TSharedPtr<SWidget> SMainMenu::GetPageFocus() const
{
	return PageButton.IsValid() ? PageButton.Pin() : FirstButton.Pin();
}

SMainMenu::EPage SMainMenu::GetPageAbove() const
{
	return Page == EPage::Host || Page == EPage::Join ? EPage::CustomGames : EPage::Matchmaking;
}

void SMainMenu::GoBack()
{
	if (OpenClip)
	{
		OpenClip.Reset();
		if (const TSharedPtr<SWidget> Row = OpenClipRow.Pin())
		{
			FSlateApplication::Get().SetAllUserFocus(Row, EFocusCause::SetDirectly); // It may be on a row that goes away.
		}
		return;
	}
	ShowPage(GetPageAbove());
}

bool SMainMenu::IsSearching() const
{
	return Travel.IsValid() && Travel->IsSearching();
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
	AddTo->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, AddTo == Rows ? MenuStyle::CardGap : 0.f)[ Row ];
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
	AddTo->AddSlot().AutoHeight()[ MenuStyle::Section(Title) ];
}

void SMainMenu::AddMapButtons(TFunction<void(const FSoftObjectPath&)> Action)
{
	for (const FPlayableMap& Map : USweepSnipeSettings::Get().Maps)
	{
		AddRow(SNew(SMenuButton).Label(Map.DisplayName).Detail(Map.Description).Picture(HudStyle::MapPicture(Map.Map))
			.OnClicked(WhenIdle([Action, Path = Map.Map]() { Action(Path); })));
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
	AddTo = List; // Until the next page.
}

void SMainMenu::AddMatches()
{
	BeginList(LOCTEXT("MatchesSection", "PAST MATCHES"));
	const FDateTime Now = FDateTime::UtcNow();
	for (const FPastMatch& Match : History->Matches)
	{
		AddSetting(MatchHistory::Title(Match), MatchHistory::Detail(Match, Now), MatchHistory::Replay(Match.ReplayVersion), [this, Match]() { Watch(Match); });
	}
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
		const FGuid Id = Clip.Clip.Id;
		const TSharedRef<SMenuButton> Row = AddRow(SNew(SMenuButton).Label(MatchHistory::Title(Clip)).Detail(MatchHistory::Detail(Clip, Now)).Value(MatchHistory::WhyNot(Clip.ReplayVersion).IsEmpty() ? FText::GetEmpty() : MatchHistory::Replay(Clip.ReplayVersion))
			.IsCurrent_Lambda([this, Id]() { return OpenClip == Id; }));
		Row->SetOnClicked(WhenIdle([this, Id, WeakRow = TWeakPtr<SWidget>(Row->GetFocusTarget())]()
		{
			Message = FText::GetEmpty();
			OpenClip = OpenClip == Id ? TOptional<FGuid>() : Id;
			OpenClipRow = WeakRow;
		}));
		AddTo->AddSlot().AutoHeight().Padding(20.f, 0.f, 0.f, 0.f)
		[
			SNew(SVerticalBox).Visibility_Lambda([this, Id]() { return OpenClip == Id ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SMenuButton).Label(LOCTEXT("WatchClip", "Watch")).IsCurrent(false).OnClicked(WhenIdle([this, Clip]() { WatchClip(Clip); }))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SMenuButton).Label(LOCTEXT("DeleteClip", "Delete this clip")).Detail(LOCTEXT("DeleteDetail", "This can't be undone")).IsCurrent(false)
				.OnClicked(WhenIdle([this, Clip]() { DeleteClip(Clip); }))
			]
		];
	}
}

void SMainMenu::WatchClip(const FSavedClip& Clip)
{
	Message = MatchHistory::WhyNot(Clip.ReplayVersion);
	UReplayDownloads* Replays = GetReplays();
	if (!Message.IsEmpty() || !Replays)
	{
		return;
	}
	Travel->StopSearch();
	StatsService.Cancel(); // New clips in the list mustn't stop it.
	PageInfo = LOCTEXT("Opening", "Getting the replay.");
	Replays->Open(Clip.Clip, WhenOpened());
}

void SMainMenu::DeleteClip(const FSavedClip& Clip)
{
	// Whatever comes of it, the list shows it.
	Clips.Reset();
	StatsService.DeleteClip(Clip.Clip.Id, [this](const FText& Error, const FSavedClips& NewClips) { ShowClips(Error, NewClips); });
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
	if (InKeyEvent.GetKey() == EKeys::Escape && Page != EPage::Matchmaking)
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

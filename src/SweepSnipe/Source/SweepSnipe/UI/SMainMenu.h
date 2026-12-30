// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Online/StatsService.h"
#include "Player/KeyBinds.h"
#include "Settings/SweepSnipeSettings.h"
#include "UObject/WeakObjectPtr.h"
#include "Widgets/SCompoundWidget.h"

class APlayerController;
class SGlobe;
class SJoinCodeBox;
class SMenuButton;
class SProfileButton;
class SVerticalBox;
class UReplayDownloads;
class USweepSnipeTravelSubsystem;

/** The main menu: matchmaking and its leaderboard, custom games to host or join by code, quit, and at the top right your profile with stats, past matches, clips and settings. Escape goes back a page, or stops hosting or joining. */
class SMainMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMainMenu) {}
		SLATE_ARGUMENT(TWeakObjectPtr<APlayerController>, PlayerController)
		SLATE_ARGUMENT(TWeakObjectPtr<USweepSnipeTravelSubsystem>, Travel)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent) override;
	/** Before the address box, which has its own use for Escape. */
	virtual FReply OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	/** Before the rows, when it's the key the player chose. */
	virtual FReply OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	enum class EPage : uint8
	{
		Root,
		/** To find an opponent, or go to the leaderboard. */
		Matchmaking,
		/** How the search is going, in front of the globe. */
		Searching,
		/** To host or join one. */
		CustomGames,
		Host,
		Join,
		Stats,
		History,
		Clips,
		/** One of them. */
		Clip,
		Leaderboard,
		Settings,
	};

	/** What the settings page shows at the right. */
	enum class ESettingsTab : uint8
	{
		Controls,
		Sound,
		Graphics,
	};

	void ShowPage(EPage NewPage);
	/** Whether the right of the page is darkened for what it has there, also while that's still loading. */
	bool HasSide() const;
	/** Where Back and Escape go from this page. */
	EPage GetPageAbove() const;
	void GoBack();
	/** The settings page's button for a tab. */
	void AddTab(ESettingsTab NewTab, const FText& Label, const FText& Detail);
	/** At the left of the matchmaking page and the leaderboard. */
	void AddMatchmakingRows();
	bool IsSearching() const;
	/** The profile's pages, at the left of each: stats, past matches and clips, and the way to the settings. */
	void AddProfileTabs();
	void AddRows(const FText& Title, const TArray<TSharedRef<SMenuButton>>& NewRows);
	TSharedRef<SMenuButton> AddButton(const TAttribute<FText>& Label, const TAttribute<FText>& Detail, TFunction<void()> Action);
	/** A button for each map. */
	void AddMapButtons(TFunction<void(const FSoftObjectPath&)> Action);
	/** A row that shows a setting's value and changes it when clicked. */
	TSharedRef<SMenuButton> AddSetting(const FText& Label, const TAttribute<FText>& Detail, const TAttribute<FText>& Value, TFunction<void()> Action);
	TSharedRef<SMenuButton> AddRow(const TSharedRef<SMenuButton>& Row);
	/** A small title and a line above the rows that follow. */
	void AddSection(const FText& Title);
	/** Runs Action on a click, unless a travel is under way. */
	FSimpleDelegate WhenIdle(TFunction<void()> Action);
	/** A row for each action, that waits for its new key once clicked. */
	void AddKeyBinds();
	/** The key pressed for Binding. Escape leaves it as it was. */
	void BindKey(const FKey& Key);
	void JoinTyped();
	/** What the service said for a page. What the page shows stays as it is unless that's new, so that it doesn't flash. */
	template <typename T>
	void Refresh(EPage ItsPage, TOptional<T>& Shown, const FText& Error, const T& New);
	/** Goes to the stats page and asks for them. Those from before show meanwhile. */
	void LoadStats();
	/** For the profile button: the last one known, and a new one from the service when it may have changed. */
	void LoadRating();
	void KeepRating(int64 NewRating);
	/** The same for the leaderboard. */
	void LoadLeaderboard();
	/** The same for past matches. */
	void LoadHistory();
	/** A row for each past match, that plays its replay. */
	void AddMatches();
	void Watch(const FPastMatch& Match);
	/** Goes to the page of saved clips and asks for them. */
	void LoadClips();
	/** What the service said of them, for that page. */
	void ShowClips(const FText& Error, const FSavedClips& NewClips);
	void AddClips();
	void WatchClip();
	void DeleteClip();
	/** At the right, for rows that may not fit: they go there until AddTo is set back. */
	void BeginList(const FText& Title);
	/** What to do once a replay has been opened or not. */
	TFunction<void(const FText& Error)> WhenOpened();
	UReplayDownloads* GetReplays() const;
	/** How the search for an opponent is going, for the bottom of other pages than its own. Empty when there's none. */
	FText GetSearchText() const;
	FText GetSearchStatus() const;
	/** As in 1:05. */
	FText GetSearchTime() const;
	void Quit();
	FText GetMessage() const;

	TWeakObjectPtr<APlayerController> PlayerController;
	TWeakObjectPtr<USweepSnipeTravelSubsystem> Travel;
	TSharedPtr<SVerticalBox> Rows;
	/** At the right of the screen, for a page's input, settings, stats or leaderboard. */
	TSharedPtr<SVerticalBox> SideRows;
	/** Which of the two new rows go in. */
	TSharedPtr<SVerticalBox> AddTo;
	TSharedPtr<SJoinCodeBox> AddressBox;
	/** Takes the focus when the menu gets it. */
	TWeakPtr<SWidget> FirstFocus;
	/** The first row of each column. */
	TWeakPtr<SWidget> FirstButton;
	TWeakPtr<SWidget> FirstSetting;
	FText Heading;
	/** What the page has to say, at the bottom of the screen. */
	FText PageInfo;
	/** What went wrong, under it. */
	mutable FText Message;
	EPage Page = EPage::Root;
	ESettingsTab Tab = ESettingsTab::Controls;
	/** The action that waits for a key. */
	TOptional<EKeyBind> Binding;
	/** Until it's released, or another key is pressed. */
	FKey LastBound;
	FStatsService StatsService;
	/** Of its own, for the dots on the globe to come while the player goes on to other pages. */
	FStatsService DotsService;
	TSharedPtr<SGlobe> Globe;
	/** The same, for the rating on the profile button. */
	FStatsService ProfileService;
	TSharedPtr<SProfileButton> ProfileButton;
	/** On Steam. */
	FString PlayerName;
	/** This player's, once it's known. */
	TOptional<int64> Rating;
	/** Asked for the dots since the menu opened, which is after each match. */
	bool bAskedForDots = false;
	bool bHasDots = false;
	/** Once they're here. Kept while the menu is open, to show at once. */
	TOptional<FPlayerStats> Stats;
	TOptional<FLeaderboard> Leaderboard;
	TOptional<FMatchHistory> History;
	TOptional<FSavedClips> Clips;
	/** The one whose page it is. */
	FSavedClip Chosen;
};

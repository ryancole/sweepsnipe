// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Settings/SweepSnipeSettings.h"
#include "UObject/WeakObjectPtr.h"
#include "Widgets/SCompoundWidget.h"

class APlayerController;
class SEditableTextBox;
class SMenuButton;
class SVerticalBox;
class USweepSnipeTravelSubsystem;

/** The main menu: practice, play a bot, host a duel, join one, quit. Escape goes back a page, or stops joining. */
class SMainMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMainMenu) {}
		SLATE_ARGUMENT(TWeakObjectPtr<APlayerController>, PlayerController)
		SLATE_ARGUMENT(TWeakObjectPtr<USweepSnipeTravelSubsystem>, Travel)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent) override;
	/** Before the address box, which has its own use for Escape. */
	virtual FReply OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	enum class EPage : uint8
	{
		Root,
		Practice,
		Bot,
		Host,
		Join,
	};

	void ShowPage(EPage NewPage);
	TSharedRef<SMenuButton> AddButton(const TAttribute<FText>& Label, const TAttribute<FText>& Detail, TFunction<void()> Action);
	/** A button for each map of one kind. */
	void AddMapButtons(bool bDuel, TFunction<void(const FSoftObjectPath&)> Action);
	/** Steps through the difficulties. */
	void AddDifficultyButton();
	void JoinTyped();
	/** Host through Steam rather than by address: the player's choice, if Steam is there. */
	bool IsHostingOnSteam() const;
	void Quit();
	FText GetMessage() const;

	TWeakObjectPtr<APlayerController> PlayerController;
	TWeakObjectPtr<USweepSnipeTravelSubsystem> Travel;
	TSharedPtr<SVerticalBox> Rows;
	TSharedPtr<SEditableTextBox> AddressBox;
	/** Takes the focus when the menu gets it. */
	TWeakPtr<SWidget> FirstFocus;
	FText Heading;
	mutable FText Message;
	EPage Page = EPage::Root;
	bool bPreferSteam = true;
	EBotDifficulty BotDifficulty = EBotDifficulty::Normal;
	int32 PracticeBots = 0;
	bool bBotWhileWaiting = false;
};

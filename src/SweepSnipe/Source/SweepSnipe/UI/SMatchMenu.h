// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "Widgets/SCompoundWidget.h"

class SMenuButton;
class SVerticalBox;
class USweepSnipeTravelSubsystem;

/** What the menus shown while in a match have in common: a column of rows over the dimmed level, and ways to get an opponent in or leave. */
class SMatchMenu : public SCompoundWidget
{
public:
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent) override;
	/** Escape goes back from the friends page. */
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

protected:
	/** Call from Construct. Header goes between the title and the rows, on the main page only. */
	void Build(TWeakObjectPtr<USweepSnipeTravelSubsystem> InTravel, const FText& InTitle, float BackgroundOpacity, const TSharedRef<SWidget>& Header, FSimpleDelegate InOnLeave, FSimpleDelegate InOnQuit);

	/** Rows of the main page above the shared ones. */
	virtual void AddMainRows() = 0;

	void AddButton(const TAttribute<FText>& Label, const TAttribute<FText>& Detail, FSimpleDelegate OnClicked);
	bool IsOnFriendsPage() const { return bOnFriendsPage; }

	TWeakObjectPtr<USweepSnipeTravelSubsystem> Travel;

private:
	void ShowMain();
	void ShowFriends();
	void ClearPage();
	void FocusFirst();

	FText Title;
	FSimpleDelegate OnLeave;
	FSimpleDelegate OnQuit;
	TSharedPtr<SVerticalBox> Rows;
	TWeakPtr<SWidget> FirstFocus;
	/** What the last button did, when it doesn't show. */
	FText Notice;
	bool bOnFriendsPage = false;
};

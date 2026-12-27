// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "Widgets/SCompoundWidget.h"

class SMenuButton;
class SVerticalBox;
class USweepSnipeTravelSubsystem;

/** What the menus shown while in a match have in common: rows, and ways to get an opponent in or leave. */
class SMatchMenu : public SCompoundWidget
{
public:
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent) override;
	/** Escape goes back to the main page. */
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnKeyUp(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual void OnFocusChanging(const FWeakWidgetPath& PreviousFocusPath, const FWidgetPath& NewWidgetPath, const FFocusEvent& InFocusEvent) override;

protected:
	/** Call from Construct, with a Layout that has MakeRows() in it. */
	void Build(TWeakObjectPtr<USweepSnipeTravelSubsystem> InTravel, FSimpleDelegate InOnLeave, FSimpleDelegate InOnQuit, const TSharedRef<SWidget>& Layout);
	TSharedRef<SWidget> MakeRows();

	/** Heading for the page on screen. */
	FText GetTitle(const FText& MainTitle) const;
	/** What the last button did, when it doesn't show. */
	FText GetNotice() const { return Notice; }

	/** Rows of the main page above the shared ones. */
	virtual void AddMainRows() = 0;

	virtual TSharedRef<SMenuButton> MakeButton(const TAttribute<FText>& Label, const TAttribute<FText>& Detail, FSimpleDelegate OnClicked) const;
	TSharedRef<SMenuButton> AddButton(const TAttribute<FText>& Label, const TAttribute<FText>& Detail, FSimpleDelegate OnClicked);
	bool IsOnMainPage() const { return PageTitle.IsEmpty(); }
	void ShowMain();
	/** Another page, with a way back and the rows AddRows adds. */
	void ShowPage(const FText& NewTitle, TFunctionRef<void()> AddRows);

	TWeakObjectPtr<USweepSnipeTravelSubsystem> Travel;

private:
	void ShowFriends();
	/** Push to talk: the game doesn't get keys while a menu is up. */
	void SetTalkKey(bool bDown) const;
	void ClearPage();
	void FocusFirst();

	FSimpleDelegate OnLeave;
	FSimpleDelegate OnQuit;
	TSharedPtr<SVerticalBox> Rows;
	TWeakPtr<SWidget> FirstFocus;
	FText Notice;
	/** Empty on the main page. */
	FText PageTitle;
};

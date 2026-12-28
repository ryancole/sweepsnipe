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
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual void OnFocusChanging(const FWeakWidgetPath& PreviousFocusPath, const FWidgetPath& NewWidgetPath, const FFocusEvent& InFocusEvent) override;

protected:
	/** Call from Construct, with a Layout that has MakeRows() in it. */
	void Build(TWeakObjectPtr<USweepSnipeTravelSubsystem> InTravel, FSimpleDelegate InOnLeave, FSimpleDelegate InOnQuit, const TSharedRef<SWidget>& Layout);
	TSharedRef<SWidget> MakeRows();

	/** Heading for the page on screen. */
	FText GetTitle(const FText& MainTitle) const;
	/** What the last button did, when it doesn't show. */
	FText GetNotice() const { return Notice; }
	void SetNotice(const FText& Text) { Notice = Text; }

	/** Rows of the main page above the shared ones. */
	virtual void AddMainRows() = 0;

	TSharedRef<SMenuButton> AddButton(const TAttribute<FText>& Label, const TAttribute<FText>& Detail, FSimpleDelegate OnClicked);
	/** A row that shows a setting's value and changes it when clicked, to put in the layout. */
	TSharedRef<SMenuButton> MakeSetting(const FText& Label, const TAttribute<FText>& Value, FSimpleDelegate OnClicked);
	/** The first row of the page on screen. */
	TSharedPtr<SWidget> GetFirstFocus() const { return FirstFocus.Pin(); }
	bool IsOnMainPage() const { return PageTitle.IsEmpty(); }
	void ShowMain();
	/** Another page, with a way back and the rows AddRows adds. */
	void ShowPage(const FText& NewTitle, TFunctionRef<void()> AddRows);

	TWeakObjectPtr<USweepSnipeTravelSubsystem> Travel;

private:
	TSharedRef<SMenuButton> AddRow(const TSharedRef<SMenuButton>& Row);
	/** Runs OnClicked, which can remove its button, or the whole menu. */
	FSimpleDelegate KeepingAlive(FSimpleDelegate OnClicked);
	void ShowFriends();
	/** The player's own, but for their keys, which a match reads when it's joined. */
	void ShowSettings();
	/** Push to talk: the game doesn't get keys while a menu is up. */
	void SetTalkKey(bool bDown) const;
	static bool IsTalkKey(const FKey& Key);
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

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "Widgets/SCompoundWidget.h"

class SMenuButton;
class SVerticalBox;
class USweepSnipeTravelSubsystem;

/**
 * What the menus shown while in a match have in common: rows at the left that are always there, what Settings and Invite open at
 * the right, and ways back and out at the bottom left.
 */
class SMatchMenu : public SCompoundWidget
{
public:
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent) override;
	/** Escape closes what's open at the right. */
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnKeyUp(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual void OnFocusChanging(const FWeakWidgetPath& PreviousFocusPath, const FWidgetPath& NewWidgetPath, const FFocusEvent& InFocusEvent) override;

protected:
	/** Call from Construct, with a Layout that has MakeRows(), MakeSideRows() and MakeExits() in it. */
	void Build(TWeakObjectPtr<USweepSnipeTravelSubsystem> InTravel, FSimpleDelegate InOnLeave, const TSharedRef<SWidget>& Layout);
	TSharedRef<SWidget> MakeRows();
	/** The column at the right, for what's open. */
	TSharedRef<SWidget> MakeSideRows();
	/** An overlay slot's content: Back, while something is open, and the way out of the match. */
	TSharedRef<SWidget> MakeExits();
	bool IsSideOpen() const { return Side != ESide::None; }
	void CloseSide();
	/** The first row at the right. Null while nothing is open, or there's nothing to press. */
	TSharedPtr<SWidget> GetSideFocus() const { return FirstSide.Pin(); }
	/** The row at the left that opened what's at the right, or the first. */
	TSharedPtr<SWidget> GetRowFocus() const;

	/** What the last button did, when it doesn't show. */
	FText GetNotice() const { return Notice; }
	void SetNotice(const FText& Text) { Notice = Text; }

	/** Rows above the shared ones. */
	virtual void AddMainRows() = 0;

	/** A row at the left. The first takes the focus when the menu gets it. */
	void AddRow(const TSharedRef<SMenuButton>& Row);
	/** Runs OnClicked, which can remove the whole menu. */
	FSimpleDelegate KeepingAlive(FSimpleDelegate OnClicked);
	TSharedPtr<SWidget> GetFirstFocus() const { return FirstFocus.Pin(); }

	TWeakObjectPtr<USweepSnipeTravelSubsystem> Travel;

private:
	enum class ESide : uint8
	{
		None,
		Friends,
		Settings,
	};

	void OpenSide(ESide NewSide);
	void AddFriends();
	/** The player's own, but for their keys, which a match reads when it's joined. */
	void AddSettings();
	void AddSideSection(const FText& Title);
	void AddSideRow(const TSharedRef<SMenuButton>& Row);
	/** Push to talk: the game doesn't get keys while a menu is up. */
	void SetTalkKey(bool bDown) const;
	static bool IsTalkKey(const FKey& Key);

	FSimpleDelegate OnLeave;
	TSharedPtr<SVerticalBox> Rows;
	TSharedPtr<SVerticalBox> SideRows;
	TWeakPtr<SWidget> FirstSide;
	TWeakPtr<SWidget> FirstFocus;
	TWeakPtr<SWidget> FriendsRow;
	TWeakPtr<SWidget> SettingsRow;
	FText Notice;
	ESide Side = ESide::None;
};

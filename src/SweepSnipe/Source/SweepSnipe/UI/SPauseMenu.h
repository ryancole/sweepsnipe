// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "Widgets/SCompoundWidget.h"

class SMenuButton;
class SVerticalBox;
class USweepSnipeTravelSubsystem;

/**
 * The in-match menu: resume, leave, quit and, when hosting on Steam, ways to get an opponent in. The match goes on
 * behind it, except when playing alone. Escape goes back.
 */
class SPauseMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPauseMenu) {}
		SLATE_ARGUMENT(TWeakObjectPtr<USweepSnipeTravelSubsystem>, Travel)
		SLATE_EVENT(FSimpleDelegate, OnResume)
		SLATE_EVENT(FSimpleDelegate, OnLeave)
		SLATE_EVENT(FSimpleDelegate, OnQuit)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent) override;
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	void ShowMain();
	void ShowFriends();
	void ClearPage();
	void FocusFirst();
	void AddButton(const FText& Label, const FText& Detail, FSimpleDelegate OnClicked);

	TWeakObjectPtr<USweepSnipeTravelSubsystem> Travel;
	FSimpleDelegate OnResume;
	FSimpleDelegate OnLeave;
	FSimpleDelegate OnQuit;
	TSharedPtr<SVerticalBox> Rows;
	TWeakPtr<SWidget> FirstFocus;
	/** What the last button did, when it doesn't show. */
	FText Notice;
	bool bOnFriendsPage = false;
};

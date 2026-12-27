// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/SMatchMenu.h"

/** The in-match menu: resume, leave, quit and ways to get an opponent in. The match goes on behind it. Escape goes back. */
class SPauseMenu : public SMatchMenu
{
public:
	SLATE_BEGIN_ARGS(SPauseMenu) {}
		SLATE_ARGUMENT(TWeakObjectPtr<USweepSnipeTravelSubsystem>, Travel)
		SLATE_EVENT(FSimpleDelegate, OnResume)
		SLATE_EVENT(FSimpleDelegate, OnLeave)
		SLATE_EVENT(FSimpleDelegate, OnQuit)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

protected:
	virtual void AddMainRows() override;

private:
	FSimpleDelegate OnResume;
};

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

/**
 * Who the player is, at the top right of the main menu: their name and rank, like their row in the lobby, with its icon and their rating at the
 * right once that's known. Leads to their profile.
 */
class SProfileButton : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SProfileButton) {}
		/** On Steam. Empty without it. */
		SLATE_ARGUMENT(FText, Name)
		SLATE_ATTRIBUTE(TOptional<int64>, Rating)
		/** Their profile is on screen. */
		SLATE_ATTRIBUTE(bool, IsCurrent)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** What to focus to select it. */
	TSharedRef<SWidget> GetFocusTarget() const { return Button.ToSharedRef(); }

private:
	bool IsLit() const;

	TSharedPtr<SWidget> Button;
};

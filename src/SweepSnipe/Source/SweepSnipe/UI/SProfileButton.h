// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SPlateButton;

/**
 * Who the player is, at the top right of the main menu: their rank's icon, their name and their rating, once
 * that's known. Leads to their profile. White while that's open, like the sections beside it.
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
	TSharedRef<SWidget> GetFocusTarget() const;

private:
	bool IsLit() const;

	TSharedPtr<SPlateButton> Button;
};

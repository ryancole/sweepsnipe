// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SPlateButton;

/** A cog at the right of the profile button, as high as it is. Leads to the settings. */
class SSettingsButton : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SSettingsButton) {}
		/** The settings are on screen. */
		SLATE_ATTRIBUTE(bool, IsCurrent)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** What to focus to select it. */
	TSharedRef<SWidget> GetFocusTarget() const;

private:
	TSharedPtr<SPlateButton> Button;
};
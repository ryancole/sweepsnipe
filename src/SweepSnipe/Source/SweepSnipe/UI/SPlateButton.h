// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"

/** A button at the top right of the main menu. Without Slate's focus outline: its content shows that it's lit itself. */
class SPlateButton : public SButton
{
public:
	SLATE_BEGIN_ARGS(SPlateButton) {}
		SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		SButton::Construct(SButton::FArguments()
			.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
			.ContentPadding(FMargin(0.f))
			.OnClicked_Lambda([OnClicked = InArgs._OnClicked]()
			{
				OnClicked.ExecuteIfBound();
				return FReply::Handled();
			})
			[
				InArgs._Content.Widget
			]);
	}

	/** Hovered or focused. */
	bool IsLit() const { return IsHovered() || HasAnyUserFocus().IsSet(); }

	virtual const FSlateBrush* GetFocusBrush() const override { return nullptr; }
};
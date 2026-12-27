// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Input/Reply.h"
#include "Widgets/SCompoundWidget.h"

struct FSlateBrush;

/** The look shared by the main menu, the pause menu and the loading screen. */
namespace SweepSnipe::MenuStyle
{
	inline const FLinearColor Text(0.88f, 0.93f, 0.97f, 1.f);
	inline const FLinearColor Dim(0.42f, 0.5f, 0.57f, 1.f);
	inline const FLinearColor Accent(0.3f, 0.75f, 1.f, 1.f);
	inline const FLinearColor Error(1.f, 0.4f, 0.35f, 1.f);
	inline const FLinearColor Background(0.004f, 0.006f, 0.009f, 1.f);
	/** The selected bar in the lobby. */
	inline const FLinearColor Highlight(0.24f, 0.075f, 0.03f, 0.95f);

	FSlateFontInfo Font(int32 Size, bool bBold = true);
	/** Plain white, to tint. */
	const FSlateBrush* White();
	/** A small title with a line under it, above the rows that follow. */
	TSharedRef<SWidget> Section(const FText& Title);
}

/** A menu row: text that lights up when hovered or focused, with a mark beside it or on a filled bar. Usable by mouse and keyboard. */
class SMenuButton : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMenuButton) : _Filled(false) {}
		SLATE_ATTRIBUTE(FText, Label)
		/** Optional smaller line underneath. */
		SLATE_ATTRIBUTE(FText, Detail)
		/** Makes the row a setting: a smaller label, with this at the right, that a click changes. */
		SLATE_ATTRIBUTE(FText, Value)
		/** Fills the row when lit, rather than marking its side. */
		SLATE_ARGUMENT(bool, Filled)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** What to focus to select this row. */
	TSharedRef<SWidget> GetFocusTarget() const { return Button.ToSharedRef(); }

private:
	bool IsLit() const;

	TSharedPtr<SWidget> Button;
	FSimpleDelegate OnClicked;
};

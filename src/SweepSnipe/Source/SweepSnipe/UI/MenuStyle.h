// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Input/Reply.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Input/SSlider.h"

struct FSlateBrush;

/** 1 for the next value, -1 for the one before. */
DECLARE_DELEGATE_OneParam(FOnMenuStep, int32);

/**
 * The look shared by the main menu, the lobby, the pause menu and the loading screen. Menus have their title and the
 * buttons that lead from page to page in a column on the left, and a page's input and settings in one on the right. What
 * they have to tell the player, such as what the match is waiting for, is at the bottom center.
 */
namespace SweepSnipe::MenuStyle
{
	inline const FLinearColor Text(0.88f, 0.93f, 0.97f, 1.f);
	inline const FLinearColor Dim(0.42f, 0.5f, 0.57f, 1.f);
	inline const FLinearColor Accent(0.3f, 0.75f, 1.f, 1.f);
	/** The one in use, of rows to pick from. Not Accent, which marks the row that's hovered or focused. */
	inline const FLinearColor Current(1.f, 0.6f, 0.12f, 1.f);
	inline const FLinearColor Error(1.f, 0.4f, 0.35f, 1.f);
	inline const FLinearColor Background(0.004f, 0.006f, 0.009f, 1.f);

	// A player's row: the lobby's, and the profile button that looks like one.
	inline const FLinearColor MyPlate(0.03f, 0.13f, 0.22f, 0.9f);
	/** Hovered or focused. */
	inline const FLinearColor MyLitPlate(0.05f, 0.24f, 0.4f, 0.95f);
	inline const FLinearColor RatingPlate(0.008f, 0.012f, 0.018f, 0.92f);
	/** Dim is hard to read on them. */
	inline const FLinearColor PlateLabel(0.65f, 0.72f, 0.78f, 1.f);
	inline constexpr float PlayerRowHeight = 56.f;
	/** Of the cell at its right, with the icon of their rank and their rating. */
	inline constexpr float RatingWidth = 124.f;
	inline constexpr float RankIconSize = 38.f;
	// At the top right of the main menu: together as wide as what pages have under them.
	inline constexpr float ProfileButtonWidth = 372.f;
	inline constexpr float SettingsButtonWidth = 60.f;
	inline constexpr float TopButtonGap = 8.f;

	/**
	 * Where every menu's columns start, down from the top of the screen, which is 1080 high. Not centered: a menu would jump
	 * whenever a page has more or fewer rows. The tallest page, the key binds, needs about 770 below it.
	 */
	inline constexpr float Top = 200.f;

	FSlateFontInfo Font(int32 Size, bool bBold = true);
	/** Plain white, to tint. */
	const FSlateBrush* White();
	/** A small title with a line under it, above the rows that follow. */
	TSharedRef<SWidget> Section(const FText& Title, const FLinearColor& Color = Dim);
	struct FInfoLine
	{
		TAttribute<FText> Text;
		FLinearColor Color = MenuStyle::Text;
	};
	/** An overlay slot's content: lines at the bottom center of the screen, on a dark panel. Empty ones take no room. */
	TSharedRef<SWidget> Info(const TArray<FInfoLine>& Lines);
	/** Goes behind a menu with a column at each side, over the level. RightWidth is how much of the right side has text, margin included. */
	TSharedRef<SWidget> SideFade(float RightWidth = 540.f);
	/** Goes behind a menu with only the left column, over the level. */
	TSharedRef<SWidget> LeftFade();
	/**
	 * Where an arrow key goes from anywhere in Column, for one of two columns whose rows aren't level: Slate wouldn't find the
	 * other by itself. It stays put when GetTarget gives nothing.
	 */
	void LinkColumn(const TSharedRef<SWidget>& Column, EUINavigation Direction, TFunction<TSharedPtr<SWidget>()> GetTarget);
}

/** A menu row: text that lights up when hovered or focused, with a mark beside it. Usable by mouse and keyboard. */
class SMenuButton : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMenuButton) {}
		SLATE_ATTRIBUTE(FText, Label)
		/** Optional smaller line underneath. */
		SLATE_ATTRIBUTE(FText, Detail)
		/** Makes the row a setting: a smaller label, with this at the right, that a click changes. */
		SLATE_ATTRIBUTE(FText, Value)
		/** Makes the row one of several to pick from, sized like a setting: whether it's the one in use, which keeps its mark in a color of its own. */
		SLATE_ATTRIBUTE(bool, IsCurrent)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
		/** For a setting that goes both ways: the left and right arrow keys, and unless it has a slider, clicks with either button. */
		SLATE_EVENT(FOnMenuStep, OnStep)
		/** Puts a slider before the value, from 0 to 1. */
		SLATE_ATTRIBUTE(float, SliderValue)
		SLATE_EVENT(FOnFloatValueChanged, OnSlide)
		/** The player let go of the slider. */
		SLATE_EVENT(FSimpleDelegate, OnSlideEnd)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** What to focus to select this row. */
	TSharedRef<SWidget> GetFocusTarget() const { return Button.ToSharedRef(); }

private:
	bool IsLit() const;

	TSharedPtr<SWidget> Button;
	FSimpleDelegate OnClicked;
	FOnMenuStep OnStep;
};

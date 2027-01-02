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
 * The look shared by the main menu, the lobby, the pause menu and the loading screen. Menus have their title at the top
 * left, the buttons that lead to pages in a column under it, and what's on a page in one on the right. Opening a page
 * never takes away the button that did: it stays, marked as open. Ways back and out are at the bottom left. What menus have
 * to tell the player, such as what the match is waiting for, is at the bottom center.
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

	// Cards, the buttons at the left, and panels, which hold what's at the right.
	inline const FLinearColor Card(0.0035f, 0.006f, 0.0095f, 0.84f);
	/** Hovered or focused: a card, or a row in a panel. */
	inline const FLinearColor LitCard(0.008f, 0.04f, 0.09f, 0.94f);
	inline const FLinearColor Panel(0.0035f, 0.006f, 0.0095f, 0.88f);

	// The buttons at the top right.
	inline const FLinearColor MyPlate(0.03f, 0.13f, 0.22f, 0.9f);
	/** Hovered or focused. */
	inline const FLinearColor MyLitPlate(0.05f, 0.24f, 0.4f, 0.95f);
	/** Behind a rating in the lobby. */
	inline const FLinearColor RatingPlate(0.008f, 0.012f, 0.018f, 0.92f);
	/** Dim is hard to read on them. */
	inline const FLinearColor PlateLabel(0.65f, 0.72f, 0.78f, 1.f);
	inline constexpr float PlayerRowHeight = 56.f;
	/** Of the cell at its right, with the icon of their rank and their rating. */
	inline constexpr float RatingWidth = 124.f;
	inline constexpr float RankIconSize = 38.f;
	// At the top right of the main menu. Narrow, to leave room for its sections.
	inline constexpr float ProfileButtonWidth = 190.f;
	inline constexpr float SettingsButtonWidth = 60.f;
	inline constexpr float TopButtonGap = 8.f;

	/** From the sides of the screen to what menus have there. */
	inline constexpr float Side = 80.f;
	/** Of the bar along the top of the screen, which is 1080 high. */
	inline constexpr float TopBarHeight = 112.f;
	/**
	 * Where every menu's columns start. Not centered: a menu would jump whenever a page has more or fewer rows. The tallest
	 * page, the key binds, needs about 780 below it.
	 */
	inline constexpr float Top = 200.f;
	/** From the bottom of the screen to the ways back and out. */
	inline constexpr float Bottom = 40.f;
	/** Of what's at the right. */
	inline constexpr float ColumnWidth = 460.f;
	/** Of the buttons at the left. */
	inline constexpr float CardWidth = 420.f;
	inline constexpr float CardGap = 12.f;
	/** From a panel's sides to its text. */
	inline constexpr float RowPadding = 20.f;
	/** Of a row with a map's picture. */
	inline constexpr float MapRowHeight = 92.f;

	FSlateFontInfo Font(int32 Size, bool bBold = true);
	/** Bold, and spaced for text in capitals. */
	FSlateFontInfo Capitals(int32 Size);
	/** Plain white, to tint. */
	const FSlateBrush* White();
	/** An overlay slot's content: a dark bar along the top, with the logo at the left and Content after it. */
	TSharedRef<SWidget> TopBar(const TSharedRef<SWidget>& Content);
	/** For a TopBar: what menu it is, and a line about it. */
	TSharedRef<SWidget> Title(const TAttribute<FText>& InText, const TAttribute<FText>& Detail);
	/** What's at the right of a menu goes on one. */
	TSharedRef<SWidget> MakePanel(const TSharedRef<SWidget>& Content);
	/** The outline of a card or a panel. */
	const FSlateBrush* Frame(bool bLit = false);
	/** A bar with a small title, across a panel, above the rows that follow. */
	TSharedRef<SWidget> Section(const FText& Title, const FLinearColor& Color = PlateLabel);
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

enum class EMenuButtonLook : uint8
{
	/** In a panel, across all of it. */
	Row,
	/** At the left of a menu: what opens a page, or does the main thing there. */
	Card,
	/** In the bar along the top. */
	Tab,
	/** A small card: the ways back and out. */
	Exit,
};

/** A button in a menu, that lights up when hovered or focused. Usable by mouse and keyboard. */
class SMenuButton : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMenuButton) : _Look(EMenuButtonLook::Row), _Picture(nullptr) {}
		SLATE_ARGUMENT(EMenuButtonLook, Look)
		SLATE_ATTRIBUTE(FText, Label)
		/** Optional smaller line underneath. */
		SLATE_ATTRIBUTE(FText, Detail)
		/** Makes the row a setting: with this at the right, that a click changes. */
		SLATE_ATTRIBUTE(FText, Value)
		/** Whether it's the one in use, of several to pick from, or what it leads to is on screen. It's marked in a color of its own. */
		SLATE_ATTRIBUTE(bool, IsCurrent)
		/** Behind it, dark at the left. Null for none. */
		SLATE_ARGUMENT(const FSlateBrush*, Picture)
		/** Makes a card the menu's main one: larger, with this on a bright bar at its bottom. */
		SLATE_ATTRIBUTE(FText, Call)
		/** At the right of that bar. */
		SLATE_ATTRIBUTE(FText, CallDetail)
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

	/** For an action that needs the row itself. */
	void SetOnClicked(const FSimpleDelegate& InOnClicked) { OnClicked = InOnClicked; }

	/** What to focus to select this row. */
	TSharedRef<SWidget> GetFocusTarget() const { return Button.ToSharedRef(); }

private:
	bool IsLit() const;
	TSharedRef<SWidget> MakeTab(const FArguments& InArgs) const;
	TSharedRef<SWidget> MakeCard(const FArguments& InArgs) const;
	TSharedRef<SWidget> MakeRow(const FArguments& InArgs) const;
	/** Lit while it's hovered or focused. */
	TAttribute<FSlateColor> WhenLit(const FLinearColor& Lit, const FLinearColor& Unlit) const;
	/** The same, unless it's the current one. */
	TAttribute<FSlateColor> Marked(const TAttribute<bool>& IsCurrent, const FLinearColor& Lit, const FLinearColor& Unlit, bool bCurrentFirst) const;

	TSharedPtr<SWidget> Button;
	FSimpleDelegate OnClicked;
	FOnMenuStep OnStep;
};

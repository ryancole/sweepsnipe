// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class ASweepSnipeReplayController;

/**
 * What a replay's viewer has at the bottom of the screen: the timeline, with every kill on it, and buttons for time and cameras.
 * Everything here has a key too, which the buttons name (ASweepSnipeReplayController). They never take the keyboard's focus.
 */
class SReplayViewer : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SReplayViewer) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ASweepSnipeReplayController>, Controller)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** How much of the bottom of the screen it takes, for the HUD to stay clear of. */
	static constexpr float Height = 154.f;

private:
	/** Lit is for the one in use. */
	TSharedRef<SWidget> MakeButton(TAttribute<FText> Label, TAttribute<FText> Key, TAttribute<bool> Lit, TAttribute<FLinearColor> Color, TFunction<void(ASweepSnipeReplayController&)> Do) const;
	/** Index is into the viewer's GetSlots. Nothing while there aren't as many players. */
	TSharedRef<SWidget> MakePlayerButton(int32 Index, bool bInBar) const;
	/** Of everyone, when there are more than two: they wouldn't fit between the other buttons. */
	TSharedRef<SWidget> MakeTeamButtons() const;
	FText GetNews() const;

	TWeakObjectPtr<ASweepSnipeReplayController> Controller;
};

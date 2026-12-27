// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/HudState.h"
#include "Widgets/SCompoundWidget.h"

class APlayerController;

/**
 * The in-game HUD. Reads the game into an FHudState once a frame and lays out the parts (HudWidgets.h) that show it:
 * shield top centre, grenades top left, rifle and ammo top right, motion tracker bottom left, scores bottom right, the
 * reticle over the whole view, match messages in the middle and server messages above the motion tracker. Health is never shown. Through the scope the tracker and
 * scores go away, and so does the shield unless it's damaged. Holding the score key puts the score screen over the middle,
 * in place of the messages.
 */
class SSweepSnipeHud : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SSweepSnipeHud) {}
		SLATE_ARGUMENT(TWeakObjectPtr<APlayerController>, PlayerController)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	TSharedRef<SWidget> MakeMessages() const;
	/** What the server tells everyone, such as who joined. */
	TSharedRef<SWidget> MakeNotices() const;

	TWeakObjectPtr<APlayerController> PlayerController;
	FHudState State;
};

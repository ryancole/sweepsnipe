// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

/**
 * The full-screen loading screen: where you're going, what's happening and a sweeping activity bar. Touches no UObjects,
 * so the movie player can also run it on its own thread while a map loads (with fixed text and no cancel button).
 */
class SLoadingScreen : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLoadingScreen) : _CancelVisibility(EVisibility::Collapsed) {}
		SLATE_ATTRIBUTE(FText, Title)
		SLATE_ATTRIBUTE(FText, Status)
		SLATE_ATTRIBUTE(EVisibility, CancelVisibility)
		SLATE_EVENT(FSimpleDelegate, OnCancel)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};

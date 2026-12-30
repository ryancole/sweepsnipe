// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/Input/SEditableTextBox.h"

/** Where a join code is typed. Its letters are always capitals, as in the lobby, and equally wide. */
class SJoinCodeBox : public SEditableTextBox
{
public:
	SLATE_BEGIN_ARGS(SJoinCodeBox) {}
		SLATE_ARGUMENT(FString, Code)
		/** Enter was pressed. */
		SLATE_EVENT(FSimpleDelegate, OnEnter)
	SLATE_END_ARGS()

	SWEEPSNIPE_API void Construct(const FArguments& InArgs);

private:
	FReply TypeCapital(const FGeometry& MyGeometry, const FCharacterEvent& Event);
	/** For text that wasn't typed, such as a pasted code. */
	void MakeCapital(const FText& NewText);
};

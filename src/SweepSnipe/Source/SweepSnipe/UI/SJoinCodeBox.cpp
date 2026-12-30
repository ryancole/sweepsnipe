// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SJoinCodeBox.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SEditableText.h"

void SJoinCodeBox::Construct(const FArguments& InArgs)
{
	SEditableTextBox::Construct(SEditableTextBox::FArguments()
		.Text(FText::FromString(InArgs._Code.ToUpper()))
		.HintText(INVTEXT("7K3M-Q2XP"))
		.Font(FCoreStyle::GetDefaultFontStyle("Mono", 18))
		.Padding(FMargin(12.f, 8.f))
		.SelectAllTextWhenFocused(true)
		.ClearKeyboardFocusOnCommit(false) // Escape has to reach the menu while joining.
		.OnKeyCharHandler(this, &SJoinCodeBox::TypeCapital)
		.OnTextChanged(this, &SJoinCodeBox::MakeCapital)
		.OnTextCommitted_Lambda([OnEnter = InArgs._OnEnter](const FText&, ETextCommit::Type Commit)
		{
			if (Commit == ETextCommit::OnEnter)
			{
				OnEnter.ExecuteIfBound();
			}
		}));
}

FReply SJoinCodeBox::TypeCapital(const FGeometry& MyGeometry, const FCharacterEvent& Event)
{
	const TCHAR Capital = FChar::ToUpper(Event.GetCharacter());
	// Typed in its place, rather than corrected afterwards, which would move the cursor to the end.
	return Capital == Event.GetCharacter() ? FReply::Unhandled()
		: StaticCastSharedPtr<SWidget>(EditableText)->OnKeyChar(MyGeometry, FCharacterEvent(Capital, Event.GetModifierKeys(), Event.GetInputDeviceId(), Event.IsRepeat()));
}

void SJoinCodeBox::MakeCapital(const FText& NewText)
{
	const FString Capitals = NewText.ToString().ToUpper();
	if (!Capitals.Equals(NewText.ToString(), ESearchCase::CaseSensitive))
	{
		SetText(FText::FromString(Capitals));
	}
}

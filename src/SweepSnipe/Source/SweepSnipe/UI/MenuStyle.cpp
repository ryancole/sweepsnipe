// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/MenuStyle.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

using namespace SweepSnipe;

FSlateFontInfo MenuStyle::Font(int32 Size, bool bBold)
{
	return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
}

const FSlateBrush* MenuStyle::White()
{
	return FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox"));
}

TSharedRef<SWidget> MenuStyle::Section(const FText& Title)
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Text(Title).Font(Font(11)).ColorAndOpacity(Dim)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[
			SNew(SBox).HeightOverride(2.f) // Thinner ones can vanish when the UI is scaled down.
			[
				SNew(SImage).Image(White()).ColorAndOpacity(Dim.CopyWithNewOpacity(0.5f))
			]
		];
}

namespace
{
	/** A button without Slate's focus outline: the row shows focus itself. */
	class SPlainButton : public SButton
	{
	public:
		virtual const FSlateBrush* GetFocusBrush() const override { return nullptr; }
	};
}

void SMenuButton::Construct(const FArguments& InArgs)
{
	OnClicked = InArgs._OnClicked;

	auto LitColor = [this](const FLinearColor& Lit, const FLinearColor& Unlit)
	{
		return TAttribute<FSlateColor>::CreateLambda([this, Lit, Unlit]() { return FSlateColor(IsLit() ? Lit : Unlit); });
	};

	const bool bSetting = InArgs._Value.IsSet();
	const TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Text(InArgs._Label).Font(MenuStyle::Font(bSetting ? 16 : 22, !InArgs._Filled)).ColorAndOpacity(LitColor(FLinearColor::White, MenuStyle::Text))
		];
	if (InArgs._Detail.IsBound() || !InArgs._Detail.Get().IsEmpty())
	{
		Lines->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
		[
			SNew(STextBlock).Text(InArgs._Detail).Font(MenuStyle::Font(12, false)).ColorAndOpacity(LitColor(MenuStyle::Text, MenuStyle::Dim))
		];
	}

	const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(4.f).Visibility(InArgs._Filled ? EVisibility::Hidden : EVisibility::HitTestInvisible)
			[
				SNew(SImage).Image(MenuStyle::White()).ColorAndOpacity(LitColor(MenuStyle::Accent, FLinearColor::Transparent))
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(16.f, 2.f, 0.f, 2.f)
		[
			Lines
		];
	if (bSetting)
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(16.f, 0.f, 0.f, 0.f)
		[
			SNew(STextBlock).Text(InArgs._Value).Font(MenuStyle::Font(16)).ColorAndOpacity(LitColor(FLinearColor::White, MenuStyle::Accent))
		];
	}

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SImage).Image(MenuStyle::White()).Visibility(InArgs._Filled ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
			.ColorAndOpacity(LitColor(MenuStyle::Highlight, FLinearColor::Transparent))
		]
		+ SOverlay::Slot()
		[
			SAssignNew(Button, SPlainButton)
			.IsEnabled_Lambda([this]() { return IsEnabled(); }) // Keyboard navigation asks the button, not the row.
			.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
			.ContentPadding(FMargin(0.f, 7.f))
			.OnClicked_Lambda([this]()
			{
				OnClicked.ExecuteIfBound();
				return FReply::Handled();
			})
			[
				Row
			]
		]
	];
}

bool SMenuButton::IsLit() const
{
	return Button.IsValid() && (Button->IsHovered() || Button->HasAnyUserFocus().IsSet());
}

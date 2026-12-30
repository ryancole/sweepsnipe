// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SProfileButton.h"
#include "Styling/CoreStyle.h"
#include "UI/HudStyle.h"
#include "UI/MenuStyle.h"
#include "UI/PlayerRank.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SweepSnipeProfile"

using namespace SweepSnipe;

namespace
{
	/** As wide as what other pages have under it. */
	constexpr float Width = 440.f;
	const FLinearColor LitPlate(0.05f, 0.24f, 0.4f, 0.95f);

	/** Without Slate's focus outline: the plate shows focus itself. */
	class SPlateButton : public SButton
	{
	public:
		virtual const FSlateBrush* GetFocusBrush() const override { return nullptr; }
	};
}

void SProfileButton::Construct(const FArguments& InArgs)
{
	const TAttribute<TOptional<int64>> Rating = InArgs._Rating;
	const TSharedRef<SPlateButton> Plate = SNew(SPlateButton);
	Button = Plate;
	Plate->SetButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"));
	Plate->SetContentPadding(FMargin(0.f));
	Plate->SetOnClicked(FOnClicked::CreateLambda([OnClicked = InArgs._OnClicked]()
	{
		OnClicked.ExecuteIfBound();
		return FReply::Handled();
	}));
	Plate->SetContent(
		SNew(SBox).WidthOverride(Width).HeightOverride(MenuStyle::PlayerRowHeight)
		[
			SNew(SHorizontalBox)
			// The mark that rows have.
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(4.f)
				[
					SNew(SImage).Image(MenuStyle::White())
					.ColorAndOpacity_Lambda([this, IsCurrent = InArgs._IsCurrent]() { return FSlateColor(IsCurrent.Get(false) ? MenuStyle::Current : IsLit() ? MenuStyle::Accent : MenuStyle::MyPlate); })
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SBorder).BorderImage(MenuStyle::White()).Padding(FMargin(14.f, 0.f)).VAlign(VAlign_Center)
				.BorderBackgroundColor_Lambda([this]() { return FSlateColor(IsLit() ? LitPlate : MenuStyle::MyPlate); })
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(InArgs._Name.IsEmpty() ? LOCTEXT("Profile", "Profile") : InArgs._Name).Font(MenuStyle::Font(16)).ColorAndOpacity(MenuStyle::Text)
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis) // Names can be long.
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Font(MenuStyle::Font(11, false)).ColorAndOpacity(MenuStyle::PlateLabel)
						.Text_Lambda([Rating]()
						{
							const TOptional<int64> Known = Rating.Get();
							return Known ? FPlayerRank::Of(*Known).Name : LOCTEXT("Unknown", "Stats, past matches and clips");
						})
					]
				]
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(MenuStyle::RatingWidth)
				.Visibility_Lambda([Rating]() { return Rating.Get() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				[
					SNew(SBorder).BorderImage(MenuStyle::White()).BorderBackgroundColor(MenuStyle::RatingPlate).Padding(FMargin(10.f, 0.f)).VAlign(VAlign_Center)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(SBox).WidthOverride(MenuStyle::RankIconSize).HeightOverride(MenuStyle::RankIconSize)
							[
								SNew(SImage).Image_Lambda([Rating]() { return Rating.Get() ? HudStyle::Brush(FPlayerRank::Of(*Rating.Get()).Icon) : FStyleDefaults::GetNoBrush(); })
							]
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
						[
							SNew(STextBlock).Font(MenuStyle::Font(16)).ColorAndOpacity(MenuStyle::Text)
							.Text_Lambda([Rating]() { return Rating.Get() ? FText::AsNumber(*Rating.Get()) : FText::GetEmpty(); })
						]
					]
				]
			]
		]);
	ChildSlot[ Plate ];
}

bool SProfileButton::IsLit() const
{
	return Button.IsValid() && (Button->IsHovered() || Button->HasAnyUserFocus().IsSet());
}

#undef LOCTEXT_NAMESPACE

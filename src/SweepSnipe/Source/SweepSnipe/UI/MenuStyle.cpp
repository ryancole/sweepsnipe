// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/MenuStyle.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Types/NavigationMetaData.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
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

namespace
{
	/** Dark at the sides, behind the text, and clear in the middle, where the map shows. */
	class SSideFade : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSideFade) {}
			SLATE_ARGUMENT(float, RightWidth)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			RightWidth = InArgs._RightWidth;
			SetVisibility(EVisibility::HitTestInvisible);
		}

		virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override { return FVector2D::ZeroVector; }

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
			FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override
		{
			const FVector2f Size(Geometry.GetLocalSize());
			const FLinearColor Color = MenuStyle::Background * WidgetStyle.GetColorAndOpacityTint();
			// Stops across a vertical line run along the box. The text at the left is 540 wide with its margin.
			const float ClearTo = FMath::Clamp(Size.X - RightWidth - 120.f, 0.38f * Size.X, 0.57f * Size.X);
			const float ClearFrom = ClearTo - 0.04f * Size.X;
			FSlateDrawElement::MakeGradient(Out, LayerId, Geometry.ToPaintGeometry(),
				{
					FSlateGradientStop(FVector2f::ZeroVector, Color.CopyWithNewOpacity(0.94f * Color.A)),
					FSlateGradientStop(FVector2f(FMath::Min(540.f, ClearFrom), 0.f), Color.CopyWithNewOpacity(0.9f * Color.A)),
					FSlateGradientStop(FVector2f(ClearFrom, 0.f), Color.CopyWithNewOpacity(0.2f * Color.A)),
					FSlateGradientStop(FVector2f(ClearTo, 0.f), Color.CopyWithNewOpacity(0.2f * Color.A)),
					FSlateGradientStop(FVector2f(FMath::Max(Size.X - RightWidth, ClearTo), 0.f), Color.CopyWithNewOpacity(0.72f * Color.A)),
					FSlateGradientStop(FVector2f(Size.X, 0.f), Color.CopyWithNewOpacity(0.85f * Color.A)),
				}, Orient_Vertical);
			return LayerId;
		}

	private:
		float RightWidth = 540.f;
	};
}

namespace
{
	/** Dark at the left only, behind the main menu's buttons, clearing by the middle. */
	class SLeftFade : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SLeftFade) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs) { SetVisibility(EVisibility::HitTestInvisible); }

		virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override { return FVector2D::ZeroVector; }

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
			FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override
		{
			const FVector2f Size(Geometry.GetLocalSize());
			const FLinearColor Color = MenuStyle::Background * WidgetStyle.GetColorAndOpacityTint();
			FSlateDrawElement::MakeGradient(Out, LayerId, Geometry.ToPaintGeometry(),
				{
					FSlateGradientStop(FVector2f::ZeroVector, Color.CopyWithNewOpacity(0.85f * Color.A)),
					FSlateGradientStop(FVector2f(0.2f * Size.X, 0.f), Color.CopyWithNewOpacity(0.68f * Color.A)),
					FSlateGradientStop(FVector2f(0.5f * Size.X, 0.f), Color.CopyWithNewOpacity(0.f)),
					FSlateGradientStop(FVector2f(Size.X, 0.f), Color.CopyWithNewOpacity(0.f)),
				}, Orient_Vertical);
			return LayerId;
		}
	};
}

TSharedRef<SWidget> MenuStyle::LeftFade()
{
	return SNew(SLeftFade);
}

TSharedRef<SWidget> MenuStyle::SideFade(float RightWidth)
{
	return SNew(SSideFade).RightWidth(RightWidth);
}

void MenuStyle::LinkColumn(const TSharedRef<SWidget>& Column, EUINavigation Direction, TFunction<TSharedPtr<SWidget>()> GetTarget)
{
	const TSharedRef<FNavigationMetaData> Navigation = MakeShared<FNavigationMetaData>();
	Navigation->SetNavigationCustom(Direction, EUINavigationRule::Custom, FNavigationDelegate::CreateLambda([GetTarget = MoveTemp(GetTarget)](EUINavigation) { return GetTarget(); }));
	Column->AddMetadata(Navigation);
}

TSharedRef<SWidget> MenuStyle::Section(const FText& Title, const FLinearColor& Color)
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Text(Title).Font(Font(11)).ColorAndOpacity(Color)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[
			SNew(SBox).HeightOverride(2.f) // Thinner ones can vanish when the UI is scaled down.
			[
				SNew(SImage).Image(White()).ColorAndOpacity(Color.CopyWithNewOpacity(0.5f))
			]
		];
}

TSharedRef<SWidget> MenuStyle::Info(const TArray<FInfoLine>& Lines)
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	for (const FInfoLine& Line : Lines)
	{
		Box->AddSlot().AutoHeight().HAlign(HAlign_Center)
		[
			SNew(STextBlock).Text(Line.Text).Font(Font(16, false)).ColorAndOpacity(Line.Color)
			.Justification(ETextJustify::Center)
			.WrapTextAt(640.f) // Not AutoWrapText: the panel is as wide as its text.
			.Margin(FMargin(0.f, 3.f))
			.Visibility_Lambda([Text = Line.Text]() { return Text.Get().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
		];
	}
	return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 0.f, 70.f).Visibility(EVisibility::HitTestInvisible)
		[
			SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Background.CopyWithNewOpacity(0.75f)).Padding(FMargin(20.f, 8.f))
			.Visibility_Lambda([Lines]()
			{
				return Lines.ContainsByPredicate([](const FInfoLine& Line) { return !Line.Text.Get().IsEmpty(); }) ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
			[
				Box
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

		virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override
		{
			const FKey Key = InKeyEvent.GetKey();
			if (OnStep.IsBound() && IsEnabled() && (Key == EKeys::Left || Key == EKeys::Right))
			{
				OnStep.Execute(Key == EKeys::Right ? 1 : -1);
				return FReply::Handled();
			}
			return SButton::OnKeyDown(MyGeometry, InKeyEvent);
		}

		virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
		{
			if (bStepsOnClick && IsEnabled() && MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
			{
				OnStep.ExecuteIfBound(-1);
				return FReply::Handled();
			}
			return SButton::OnMouseButtonDown(MyGeometry, MouseEvent);
		}

		FOnMenuStep OnStep;
		bool bStepsOnClick = false;
	};

	const FSliderStyle& GetSliderStyle()
	{
		static const FSliderStyle Style = []()
		{
			FSlateBrush Bar = *MenuStyle::White();
			FSlateBrush Thumb = Bar;
			Thumb.ImageSize = FVector2f(8.f, 18.f);
			return FSliderStyle()
				.SetNormalBarImage(Bar).SetHoveredBarImage(Bar).SetDisabledBarImage(Bar)
				.SetNormalThumbImage(Thumb).SetHoveredThumbImage(Thumb).SetDisabledThumbImage(Thumb)
				.SetBarThickness(3.f);
		}();
		return Style;
	}
}

void SMenuButton::Construct(const FArguments& InArgs)
{
	OnClicked = InArgs._OnClicked;
	OnStep = InArgs._OnStep;

	auto LitColor = [this](const FLinearColor& Lit, const FLinearColor& Unlit)
	{
		return TAttribute<FSlateColor>::CreateLambda([this, Lit, Unlit]() { return FSlateColor(IsLit() ? Lit : Unlit); });
	};

	const bool bSetting = InArgs._Value.IsSet();
	const bool bSmall = bSetting || InArgs._IsCurrent.IsSet();
	// What's in use has its own color; hovering it still lights up its text.
	auto MarkedColor = [this, IsCurrent = InArgs._IsCurrent](const FLinearColor& Lit, const FLinearColor& Unlit, bool bCurrentFirst)
	{
		return TAttribute<FSlateColor>::CreateLambda([this, IsCurrent, Lit, Unlit, bCurrentFirst]()
		{
			const bool bCurrent = IsCurrent.Get(false);
			return FSlateColor(bCurrent && (bCurrentFirst || !IsLit()) ? MenuStyle::Current : IsLit() ? Lit : Unlit);
		});
	};
	const bool bSlider = InArgs._SliderValue.IsSet();
	const TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Text(InArgs._Label).Font(MenuStyle::Font(bSmall ? 16 : 22)).ColorAndOpacity(MarkedColor(FLinearColor::White, MenuStyle::Text, false))
			.OverflowPolicy(ETextOverflowPolicy::Ellipsis) // Names of players can be long.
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
			SNew(SBox).WidthOverride(4.f)
			[
				SNew(SImage).Image(MenuStyle::White()).ColorAndOpacity(MarkedColor(MenuStyle::Accent, FLinearColor::Transparent, true))
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(16.f, 2.f, 0.f, 2.f)
		[
			Lines
		];
	if (bSlider)
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(16.f, 0.f, 0.f, 0.f)
		[
			SNew(SBox).WidthOverride(170.f)
			[
				SNew(SSlider).Style(&GetSliderStyle()).Value(InArgs._SliderValue)
				.OnValueChanged(InArgs._OnSlide).OnMouseCaptureEnd(InArgs._OnSlideEnd)
				.IsFocusable(false) // The row has the focus, and passes on the arrow keys.
				.SliderBarColor(MenuStyle::Dim).SliderHandleColor(LitColor(FLinearColor::White, MenuStyle::Accent))
			]
		];
	}
	if (bSetting)
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(16.f, 0.f, 0.f, 0.f)
		[
			// Beside a slider it keeps its width, or the slider would move as it's dragged.
			SNew(SBox).WidthOverride(bSlider ? FOptionalSize(60.f) : FOptionalSize()).HAlign(HAlign_Right)
			[
				SNew(STextBlock).Text(InArgs._Value).Font(MenuStyle::Font(16)).ColorAndOpacity(LitColor(FLinearColor::White, MenuStyle::Accent))
			]
		];
	}

	TSharedPtr<SPlainButton> Plain;
	ChildSlot
	[
		SAssignNew(Plain, SPlainButton)
		.IsEnabled_Lambda([this]() { return IsEnabled(); }) // Keyboard navigation asks the button, not the row.
		.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
		.ContentPadding(FMargin(0.f, 7.f))
		.OnClicked_Lambda([this, bSlider]()
		{
			OnClicked.ExecuteIfBound();
			if (!bSlider)
			{
				OnStep.ExecuteIfBound(1);
			}
			return FReply::Handled();
		})
		[
			Row
		]
	];
	Plain->OnStep = OnStep;
	Plain->bStepsOnClick = OnStep.IsBound() && !bSlider;
	Button = Plain;
}

bool SMenuButton::IsLit() const
{
	return Button.IsValid() && (Button->IsHovered() || Button->HasAnyUserFocus().IsSet());
}

// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SRatingChange.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Rendering/DrawElements.h"
#include "UI/HudStyle.h"
#include "UI/MenuStyle.h"
#include "UI/PlayerRank.h"

#define LOCTEXT_NAMESPACE "SweepSnipeMenu"

using namespace SweepSnipe;

namespace
{
	const FVector2f PanelSize(340.f, 298.f);
	const FVector2f IconCenter(170.f, 88.f);
	constexpr float IconSize = 128.f;
	constexpr float BarWidth = 260.f;
	constexpr float BarHeight = 8.f;

	/** A promotion's new icon comes down on the old one for this long, and then the burst goes out. */
	constexpr float StampSeconds = 0.25f;
	constexpr float BurstSeconds = 0.7f;
	/** How long a demotion's old icon takes to drop off. */
	constexpr float DropSeconds = 0.6f;

	const FLinearColor Gold(1.f, 0.62f, 0.12f, 1.f);

	/** From 0 at From to 1 after Seconds. */
	float Ramp(float Time, float From, float Seconds) { return FMath::Clamp((Time - From) / Seconds, 0.f, 1.f); }
	/** Fast, then slow. */
	float EaseOut(float Alpha) { return 1.f - FMath::Square(1.f - Alpha); }

	/** Draws the panel's parts, each faded with the whole. */
	struct FPainter
	{
		const FGeometry& Geometry;
		FSlateWindowElementList& Out;
		int32 Layer;
		float Opacity;

		FLinearColor Fade(const FLinearColor& Color, float Alpha = 1.f) const { return Color.CopyWithNewOpacity(Color.A * Alpha * Opacity); }

		void Box(const FVector2f& Position, const FVector2f& Size, const FSlateBrush* Brush, const FLinearColor& Color)
		{
			FSlateDrawElement::MakeBox(Out, Layer++, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Position)), Brush, ESlateDrawEffect::None, Fade(Color));
		}

		/** Scaled and turned about its middle by a render transform, so the drawing isn't rasterized anew for each size. */
		void Icon(const FPlayerRank& Rank, float Alpha, float Scale = 1.f, float Drop = 0.f, float Angle = 0.f)
		{
			if (Alpha <= 0.f)
			{
				return;
			}
			const FSlateRenderTransform Transform(Concatenate(FScale2f(Scale), FQuat2f(Angle)), FVector2f(0.f, Drop));
			FSlateDrawElement::MakeBox(Out, Layer++, Geometry.ToPaintGeometry(FVector2f(IconSize), FSlateLayoutTransform(IconCenter - IconSize * 0.5f), Transform, FVector2f(0.5f, 0.5f)),
				HudStyle::Brush(Rank.Icon), ESlateDrawEffect::None, Fade(FLinearColor::White, Alpha));
		}

		/** In the middle, unless given the left. Returns its size. */
		FVector2f Text(const FText& What, int32 FontSize, float Top, const FLinearColor& Color, float Scale = 1.f, TOptional<float> Left = {}, bool bBold = true)
		{
			const FSlateFontInfo Font = MenuStyle::Font(FontSize, bBold);
			const FVector2f Size = Measure(What, FontSize, bBold);
			const FVector2f Position(Left.Get((PanelSize.X - Size.X) * 0.5f), Top);
			FSlateDrawElement::MakeText(Out, Layer++, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Position), FSlateRenderTransform(FScale2f(Scale)), FVector2f(0.5f, 0.5f)),
				What, Font, ESlateDrawEffect::None, Fade(Color));
			return Size;
		}

		static FVector2f Measure(const FText& What, int32 FontSize, bool bBold = true)
		{
			return FVector2f(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(What, MenuStyle::Font(FontSize, bBold)));
		}

		/** A ring and rays going out from the icon, but no rays down over the text. */
		void Burst(float Alpha)
		{
			if (Alpha <= 0.f || Alpha >= 1.f)
			{
				return;
			}
			const float Reach = EaseOut(Alpha);
			const FLinearColor Color = Fade(Gold, 1.f - Alpha);
			constexpr int32 Segments = 48;
			constexpr int32 Rays = 16;
			auto On = [](float Turn, float Radius)
			{
				const float Angle = Turn * UE_TWO_PI;
				return IconCenter + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius;
			};
			TArray<FVector2f> Ring;
			for (int32 Index = 0; Index <= Segments; ++Index)
			{
				Ring.Add(On(float(Index) / Segments, FMath::Lerp(44.f, 82.f, Reach)));
			}
			FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), MoveTemp(Ring), ESlateDrawEffect::None, Color, true, 4.f * (1.f - Alpha) + 1.f);
			for (int32 Index = 0; Index < Rays; ++Index)
			{
				const float Far = Index % 2 ? 116.f : 140.f;
				const float Turn = (Index + 0.5f) / Rays;
				if (FMath::Sin(Turn * UE_TWO_PI) > 0.6f)
				{
					continue;
				}
				TArray<FVector2f> Ray = { On(Turn, FMath::Lerp(50.f, Far - 10.f, Reach)), On(Turn, FMath::Lerp(60.f, Far, FMath::Sqrt(Reach))) };
				FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), MoveTemp(Ray), ESlateDrawEffect::None, Color, true, 2.5f);
			}
			++Layer;
		}
	};
}

FRatingChangeMoment FRatingChangeMoment::At(int64 NewRating, int32 Change, float Time)
{
	const int64 OldRating = NewRating - Change;
	const float Counted = EaseOut(Ramp(Time, CountFrom, CountSeconds));
	const double Value = Counted >= 1.f ? double(NewRating) : OldRating + double(Change) * Counted;

	FRatingChangeMoment Moment;
	Moment.Rating = FMath::FloorToInt64(Value);
	Moment.Rank = &FPlayerRank::Of(Moment.Rating);
	const FPlayerRank* Next = Moment.Rank->GetNext();
	if (Next)
	{
		// The first rank has no lowest rating to speak of, so its bar is as long as the second's.
		const FPlayerRank* AfterNext = Next->GetNext();
		const int64 Low = Moment.Rank == &FPlayerRank::GetAll()[0] && AfterNext ? 2 * Next->From - AfterNext->From : Moment.Rank->From;
		Moment.Progress = FMath::Clamp(float((Value - Low) / double(Next->From - Low)), 0.f, 1.f);
	}
	else
	{
		Moment.Progress = 1.f;
	}

	if (Moment.Rank != &FPlayerRank::Of(OldRating))
	{
		const bool bUp = Change > 0;
		Moment.OldRank = bUp ? Moment.Rank - 1 : Next;
		// When the count passed the line between the two: EaseOut the other way round.
		const int64 Line = bUp ? Moment.Rank->From : Next->From;
		const float Passed = FMath::Clamp(float(Line - OldRating) / float(Change), 0.f, 1.f);
		Moment.RankAge = FMath::Max(0.f, Time - CountFrom - CountSeconds * (1.f - FMath::Sqrt(1.f - Passed)));
	}
	return Moment;
}

void SRatingChange::Construct(const FArguments& InArgs)
{
	Rating = InArgs._Rating;
	Change = InArgs._Change;
	ForceVolatile(true);
	SetVisibility(TAttribute<EVisibility>::CreateSPLambda(this, [this]() { return Change.Get() == 0 ? EVisibility::Collapsed : EVisibility::HitTestInvisible; }));
}

float SRatingChange::GetTime() const
{
	const FIntPoint Now(Rating.Get(), Change.Get());
	if (Now != Shown)
	{
		Shown = Now;
		StartTime = FPlatformTime::Seconds();
	}
	return float(FPlatformTime::Seconds() - StartTime);
}

TOptional<int64> SRatingChange::GetShownRating() const
{
	const float Time = GetTime();
	return Shown.Y == 0 ? TOptional<int64>() : FRatingChangeMoment::At(Shown.X, Shown.Y, Time).Rating;
}

bool SRatingChange::IsCounting() const
{
	const float Time = GetTime();
	return Shown.Y != 0 && Time < FRatingChangeMoment::CountFrom + FRatingChangeMoment::CountSeconds;
}

FVector2D SRatingChange::ComputeDesiredSize(float) const
{
	return FVector2D(PanelSize);
}

int32 SRatingChange::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const float Time = GetTime();
	if (Shown.Y == 0)
	{
		return LayerId;
	}
	const FRatingChangeMoment Moment = FRatingChangeMoment::At(Shown.X, Shown.Y, Time);
	const bool bUp = Shown.Y > 0;
	const FLinearColor Color = bUp ? MenuStyle::Accent : MenuStyle::Error;
	const float Age = Moment.RankAge;

	FPainter Painter{ AllottedGeometry, OutDrawElements, LayerId, InWidgetStyle.GetColorAndOpacityTint().A * Ramp(Time, 0.f, 0.3f) };
	Painter.Box(FVector2f::ZeroVector, PanelSize, MenuStyle::White(), MenuStyle::Background.CopyWithNewOpacity(0.75f));

	if (!Moment.OldRank)
	{
		Painter.Icon(*Moment.Rank, 1.f, FMath::Lerp(0.7f, 1.f, EaseOut(Ramp(Time, 0.f, 0.35f))));
	}
	else if (bUp)
	{
		// The new one comes down large and lands on the old, which gives a little.
		const float Landing = Ramp(Age, 0.f, StampSeconds);
		const float Since = Age - StampSeconds;
		Painter.Burst(Ramp(Since, 0.f, BurstSeconds));
		if (Landing < 1.f)
		{
			Painter.Icon(*Moment.OldRank, 1.f - Landing * Landing);
		}
		const float Bounce = Since > 0.f ? 0.14f * FMath::Exp(-7.f * Since) * FMath::Sin(22.f * Since) : 0.f;
		Painter.Icon(*Moment.Rank, FMath::Min(1.f, Landing * 1.5f), FMath::Lerp(2.4f, 1.f, Landing * Landing) - Bounce);
	}
	else
	{
		const float Drop = Ramp(Age, 0.f, DropSeconds);
		Painter.Icon(*Moment.Rank, Ramp(Age, 0.25f, 0.35f), FMath::Lerp(0.85f, 1.f, EaseOut(Ramp(Age, 0.25f, 0.35f))));
		Painter.Icon(*Moment.OldRank, 1.f - Drop, 1.f, 90.f * Drop * Drop, 0.6f * Drop);
	}

	// The headline pops when the rank changes.
	const bool bNews = Moment.OldRank && (!bUp || Age >= StampSeconds);
	const float Pop = bNews ? 1.f + 0.3f * (1.f - EaseOut(Ramp(Age, bUp ? StampSeconds : 0.f, 0.3f))) : 1.f;
	Painter.Text(!bNews ? LOCTEXT("DuelRating", "DUEL RATING") : bUp ? LOCTEXT("Promoted", "PROMOTED") : LOCTEXT("Demoted", "DEMOTED"),
		13, 170.f, !bNews ? MenuStyle::Dim : bUp ? Gold : MenuStyle::Error, Pop);
	Painter.Text((bNews || !Moment.OldRank ? Moment.Rank : Moment.OldRank)->Name, 18, 192.f, MenuStyle::Text);

	const FVector2f Bar((PanelSize.X - BarWidth) * 0.5f, 229.f);
	Painter.Box(Bar, FVector2f(BarWidth, BarHeight), MenuStyle::White(), FLinearColor(0.12f, 0.16f, 0.2f, 1.f));
	Painter.Box(Bar, FVector2f(BarWidth * Moment.Progress, BarHeight), MenuStyle::White(), Color);

	// The rating, with the change beside it.
	const FText Points = FText::AsNumber(Moment.Rating);
	const FText Difference = FPlayerRank::ChangeText(Shown.Y);
	constexpr float Gap = 10.f;
	const float Width = FPainter::Measure(Points, 24).X + Gap + FPainter::Measure(Difference, 16).X;
	const float Left = (PanelSize.X - Width) * 0.5f;
	const FVector2f Size = Painter.Text(Points, 24, 245.f, MenuStyle::Text, 1.f, Left);
	Painter.Text(Difference, 16, 245.f + (Size.Y - FPainter::Measure(Difference, 16).Y) * 0.6f, Color, 1.f, Left + Size.X + Gap);
	return Painter.Layer;
}

#undef LOCTEXT_NAMESPACE

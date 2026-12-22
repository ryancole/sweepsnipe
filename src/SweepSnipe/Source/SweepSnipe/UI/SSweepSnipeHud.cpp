// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SSweepSnipeHud.h"
#include "Combat/VitalsComponent.h"
#include "Engine/GameInstance.h"
#include "Fonts/FontMeasure.h"
#include "Fonts/SlateFontInfo.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/SweepSnipeGameState.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Player/SweepSnipeCharacter.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Weapons/GrenadeComponent.h"
#include "Weapons/SniperRifleComponent.h"

namespace
{
	/** Hit markers stay up this long after the server confirms a hit. */
	constexpr double HitMarkerSeconds = 0.25;

	const FSlateBrush* WhiteBrush()
	{
		return FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox"));
	}

	void DrawBox(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2D& Position, const FVector2D& Size, const FLinearColor& Color)
	{
		if (Size.X <= 0.0 || Size.Y <= 0.0)
		{
			return;
		}
		FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(FVector2f(Position))), WhiteBrush(), ESlateDrawEffect::None, Color);
	}

	void DrawLine(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2D& A, const FVector2D& B, const FLinearColor& Color, float Thickness)
	{
		TArray<FVector2f> Points = { FVector2f(A), FVector2f(B) };
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, Thickness);
	}

	void DrawText(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FString& Text, const FVector2D& Position, int32 Size, const FLinearColor& Color)
	{
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", Size);
		FSlateDrawElement::MakeText(Out, Layer, Geometry.ToPaintGeometry(FVector2f(600.f, 100.f), FSlateLayoutTransform(FVector2f(Position))), Text, Font, ESlateDrawEffect::None, Color);
	}

	/** Text centred horizontally on CenterX, top at Y. */
	void DrawCenteredText(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FString& Text, double CenterX, double Y, int32 Size, const FLinearColor& Color)
	{
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", Size);
		const FVector2D Measured = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font);
		FSlateDrawElement::MakeText(Out, Layer, Geometry.ToPaintGeometry(FVector2f(Measured), FSlateLayoutTransform(FVector2f(CenterX - Measured.X * 0.5, Y))), Text, Font, ESlateDrawEffect::None, Color);
	}

	/** Duel scores under the shield bar and the match phase in the middle of the screen. */
	int32 PaintDuel(const APlayerController& PC, FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2D& Size)
	{
		const ASweepSnipeGameState* State = PC.GetWorld() ? PC.GetWorld()->GetGameState<ASweepSnipeGameState>() : nullptr;
		const ASweepSnipePlayerState* Mine = PC.GetPlayerState<ASweepSnipePlayerState>();
		if (!State || !State->IsDuel() || !Mine)
		{
			return Layer;
		}
		const int32 MySlot = Mine->GetDuelSlot();
		int32 TheirScore = 0;
		bool bHasOpponent = false;
		for (const APlayerState* Other : State->PlayerArray)
		{
			const ASweepSnipePlayerState* OtherDuelist = Cast<ASweepSnipePlayerState>(Other);
			if (OtherDuelist && OtherDuelist != Mine && OtherDuelist->GetDuelSlot() != INDEX_NONE)
			{
				TheirScore = FMath::RoundToInt(OtherDuelist->GetScore());
				bHasOpponent = true;
			}
		}

		const FLinearColor Text(0.9f, 0.95f, 1.f, 0.95f);
		const FLinearColor Good(0.5f, 1.f, 0.6f, 1.f);
		const FLinearColor Bad(1.f, 0.4f, 0.35f, 1.f);
		const double CenterX = Size.X * 0.5;
		const FString Scores = FString::Printf(TEXT("YOU  %d  -  %d  OPPONENT      first to %d"),
			FMath::RoundToInt(Mine->GetScore()), TheirScore, State->GetKillsToWin());
		DrawCenteredText(Out, Layer, Geometry, Scores, CenterX, 50.0, 16, Text);

		const int32 Seconds = FMath::CeilToInt(State->GetPhaseTimeLeft());
		const double MessageY = Size.Y * 0.5 - 140.0;
		switch (State->GetDuelPhase())
		{
		case SweepSnipe::EDuelPhase::WaitingForPlayers:
			DrawCenteredText(Out, Layer, Geometry, bHasOpponent ? TEXT("Starting") : TEXT("Waiting for an opponent"), CenterX, MessageY, 26, Text);
			DrawCenteredText(Out, Layer, Geometry, TEXT("Warm-up: kills don't count"), CenterX, MessageY + 40.0, 16, Text);
			if (const USweepSnipeTravelSubsystem* Travel = UGameInstance::GetSubsystem<USweepSnipeTravelSubsystem>(PC.GetGameInstance()); Travel && !Travel->GetHostInfo().IsEmpty())
			{
				DrawCenteredText(Out, Layer, Geometry, Travel->GetHostInfo().ToString() + (Travel->GetJoinCode().IsEmpty() ? TEXT("") : TEXT("  (Esc to invite a friend)")), CenterX, MessageY + 66.0, 16, Text);
			}
			break;
		case SweepSnipe::EDuelPhase::Countdown:
			DrawCenteredText(Out, Layer, Geometry, FString::Printf(TEXT("Round starts in %d"), FMath::Max(Seconds, 1)), CenterX, MessageY, 30, Text);
			break;
		case SweepSnipe::EDuelPhase::RoundOver:
		{
			const int32 Scorer = State->GetLastScorerSlot();
			const bool bMine = Scorer == MySlot;
			DrawCenteredText(Out, Layer, Geometry, Scorer == INDEX_NONE ? TEXT("Round over") : (bMine ? TEXT("You scored") : TEXT("Opponent scored")),
				CenterX, MessageY, 30, Scorer == INDEX_NONE ? Text : (bMine ? Good : Bad));
			break;
		}
		case SweepSnipe::EDuelPhase::MatchOver:
		{
			const bool bWon = State->GetWinnerSlot() == MySlot;
			DrawCenteredText(Out, Layer, Geometry, bWon ? TEXT("YOU WIN") : TEXT("YOU LOSE"), CenterX, MessageY, 44, bWon ? Good : Bad);
			DrawCenteredText(Out, Layer, Geometry, FString::Printf(TEXT("New match in %d"), FMath::Max(Seconds, 1)), CenterX, MessageY + 60.0, 18, Text);
			break;
		}
		default:
			break;
		}
		return Layer;
	}
}

void SSweepSnipeHud::Construct(const FArguments& InArgs)
{
	PlayerController = InArgs._PlayerController;
	SetVisibility(EVisibility::HitTestInvisible);
}

int32 SSweepSnipeHud::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const APlayerController* PC = PlayerController.Get();
	if (PC)
	{
		// Drawn even without a pawn (between rounds), above the scope overlay.
		PaintDuel(*PC, OutDrawElements, LayerId + 4, AllottedGeometry, FVector2D(AllottedGeometry.GetLocalSize()));
	}
	const ASweepSnipeCharacter* Character = PC ? Cast<ASweepSnipeCharacter>(PC->GetPawn()) : nullptr;
	if (!Character || !Character->GetRifle() || !Character->GetVitals())
	{
		return LayerId + 4;
	}
	const USniperRifleComponent* Rifle = Character->GetRifle();
	const UGrenadeComponent* Grenades = Character->GetGrenades();
	const UVitalsComponent* Vitals = Character->GetVitals();
	const UWorld* World = Character->GetWorld();

	const FVector2D Size = FVector2D(AllottedGeometry.GetLocalSize());
	const FVector2D Center = Size * 0.5;
	const FLinearColor HudColor(0.55f, 0.85f, 1.f, 0.9f);

	// Scope overlay: black everywhere outside a circle, built from horizontal strips, plus crosshair lines.
	if (Rifle->IsScoped() && !Vitals->IsDead())
	{
		const double Radius = Size.Y * 0.46;
		const FLinearColor Black(0.f, 0.f, 0.f, 1.f);
		DrawBox(OutDrawElements, LayerId, AllottedGeometry, FVector2D(0.0, 0.0), FVector2D(Size.X, Center.Y - Radius), Black);
		DrawBox(OutDrawElements, LayerId, AllottedGeometry, FVector2D(0.0, Center.Y + Radius), FVector2D(Size.X, Center.Y - Radius + 1.0), Black);
		constexpr int32 Strips = 180;
		const double StripHeight = 2.0 * Radius / Strips;
		for (int32 Strip = 0; Strip < Strips; ++Strip)
		{
			const double Y = Center.Y - Radius + Strip * StripHeight;
			const double Dy = (Y + 0.5 * StripHeight) - Center.Y;
			const double HalfChord = FMath::Sqrt(FMath::Max(Radius * Radius - Dy * Dy, 0.0));
			DrawBox(OutDrawElements, LayerId, AllottedGeometry, FVector2D(0.0, Y), FVector2D(Center.X - HalfChord, StripHeight + 0.5), Black);
			DrawBox(OutDrawElements, LayerId, AllottedGeometry, FVector2D(Center.X + HalfChord, Y), FVector2D(Center.X - HalfChord + 1.0, StripHeight + 0.5), Black);
		}
		const FLinearColor Reticle(0.f, 0.f, 0.f, 0.85f);
		DrawLine(OutDrawElements, LayerId + 1, AllottedGeometry, FVector2D(Center.X - Radius, Center.Y), FVector2D(Center.X + Radius, Center.Y), Reticle, 1.f);
		DrawLine(OutDrawElements, LayerId + 1, AllottedGeometry, FVector2D(Center.X, Center.Y - Radius), FVector2D(Center.X, Center.Y + Radius), Reticle, 1.f);
		DrawText(OutDrawElements, LayerId + 1, AllottedGeometry, FString::Printf(TEXT("%.0fx"), Rifle->GetMagnification()), FVector2D(Center.X + Radius * 0.55, Center.Y + Radius * 0.75), 16, HudColor);
	}
	else if (!Vitals->IsDead())
	{
		// Unscoped crosshair: a small circle (spread) and a dot.
		constexpr int32 Segments = 24;
		const double Radius = 10.0;
		TArray<FVector2f> Ring;
		for (int32 Index = 0; Index <= Segments; ++Index)
		{
			const double Angle = UE_TWO_PI * Index / Segments;
			Ring.Add(FVector2f(Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius));
		}
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), Ring, ESlateDrawEffect::None, HudColor, true, 1.5f);
		DrawBox(OutDrawElements, LayerId + 1, AllottedGeometry, Center - FVector2D(1.5, 1.5), FVector2D(3.0, 3.0), HudColor);
	}

	// Hit marker, only after the server confirms.
	const bool bGrenadeHit = Grenades->GetLastHitConfirmTime() > Rifle->GetLastHitConfirmTime();
	const double SinceHit = World->GetTimeSeconds() - (bGrenadeHit ? Grenades->GetLastHitConfirmTime() : Rifle->GetLastHitConfirmTime());
	if (SinceHit >= 0.0 && SinceHit < HitMarkerSeconds)
	{
		const FLinearColor MarkerColor = (bGrenadeHit ? Grenades->WasLastHitKill() : Rifle->WasLastHitKill()) ? FLinearColor(1.f, 0.15f, 0.1f) : FLinearColor::White;
		const double Inner = 8.0;
		const double Outer = !bGrenadeHit && Rifle->WasLastHitHeadshot() ? 22.0 : 16.0;
		for (const FVector2D& Dir : { FVector2D(1, 1), FVector2D(-1, 1), FVector2D(1, -1), FVector2D(-1, -1) })
		{
			const FVector2D Unit = Dir.GetSafeNormal();
			DrawLine(OutDrawElements, LayerId + 2, AllottedGeometry, Center + Unit * Inner, Center + Unit * Outer, MarkerColor, 2.f);
		}
	}

	// Shield bar, top centre. Health is hidden.
	const FVector2D BarSize(320.0, 14.0);
	const FVector2D BarPos(Center.X - BarSize.X * 0.5, 28.0);
	DrawBox(OutDrawElements, LayerId + 2, AllottedGeometry, BarPos - FVector2D(2.0, 2.0), BarSize + FVector2D(4.0, 4.0), FLinearColor(0.f, 0.f, 0.f, 0.5f));
	DrawBox(OutDrawElements, LayerId + 3, AllottedGeometry, BarPos, FVector2D(BarSize.X * Vitals->GetShieldFraction(), BarSize.Y), FLinearColor(0.3f, 0.75f, 1.f, 0.9f));

	// Ammo, bottom right.
	const FString Ammo = Rifle->IsReloading()
		? FString::Printf(TEXT("RELOADING   / %d"), Rifle->GetReserveAmmo())
		: FString::Printf(TEXT("%d / %d"), Rifle->GetMagazineAmmo(), Rifle->GetReserveAmmo());
	DrawText(OutDrawElements, LayerId + 3, AllottedGeometry, Ammo, FVector2D(Size.X - 260.0, Size.Y - 70.0), 24, HudColor);
	const int32 GrenadeCount = Grenades->GetCount();
	DrawText(OutDrawElements, LayerId + 3, AllottedGeometry, FString::Printf(TEXT("GRENADES  %d"), GrenadeCount), FVector2D(Size.X - 260.0, Size.Y - 100.0), 16,
		GrenadeCount > 0 ? HudColor : HudColor.CopyWithNewOpacity(0.35f));

	if (Vitals->IsDead())
	{
		// Low on the screen: the death camera keeps the corpse in the middle.
		DrawCenteredText(OutDrawElements, LayerId + 3, AllottedGeometry, TEXT("DEAD"), Center.X, Size.Y * 0.8, 28, FLinearColor(1.f, 0.2f, 0.2f));
	}

	return LayerId + 4;
}

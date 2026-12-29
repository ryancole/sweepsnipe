// Copyright Epic Games, Inc. All Rights Reserved.

#include "Replay/MatchReplay.h"
#include "Combat/VitalsComponent.h"

#define LOCTEXT_NAMESPACE "SweepSnipeReplay"

namespace
{
	constexpr float Speeds[] = { 0.125f, 0.25f, 0.5f, 1.f, 2.f, 4.f };

	constexpr int32 MaxViews = 8;
	/** Further apart than this, there was a cut in between: they didn't move there. */
	constexpr float MaxGapSeconds = 0.25f;
	constexpr double MaxStepCm = 300.0;
}

namespace SweepSnipe::Replay
{
	const FString FKill::EventGroup(TEXT("Kill"));

	FString FKill::ToText() const
	{
		return FString::Printf(TEXT("%d,%d,%d,%d"), Killer, Victim, int32(Weapon), Highlight ? int32(*Highlight) : INDEX_NONE);
	}

	TOptional<FKill> FKill::FromText(const FString& Text)
	{
		TArray<FString> Parts;
		Text.ParseIntoArray(Parts, TEXT(","));
		if (Parts.Num() != 4 || Parts.ContainsByPredicate([](const FString& Part) { return !Part.IsNumeric(); }))
		{
			return {};
		}
		FKill Kill;
		Kill.Killer = FCString::Atoi(*Parts[0]);
		Kill.Victim = FCString::Atoi(*Parts[1]);
		const int32 WeaponNumber = FCString::Atoi(*Parts[2]);
		const int32 HighlightNumber = FCString::Atoi(*Parts[3]);
		if (WeaponNumber < 0 || WeaponNumber > int32(EWeaponKind::Melee) || HighlightNumber > int32(EAnnouncement::MatchPoint))
		{
			return {};
		}
		Kill.Weapon = EWeaponKind(WeaponNumber);
		if (HighlightNumber >= 0)
		{
			Kill.Highlight = EAnnouncement(HighlightNumber);
		}
		return Kill;
	}

	FText FKill::GetLabel() const
	{
		if (Highlight)
		{
			switch (*Highlight)
			{
			case EAnnouncement::Headshot: return LOCTEXT("Headshot", "Headshot");
			case EAnnouncement::RocketKill: return LOCTEXT("RocketKill", "Rocket");
			case EAnnouncement::LongShot: return LOCTEXT("LongShot", "Long shot");
			case EAnnouncement::NoScope: return LOCTEXT("NoScope", "No scope");
			case EAnnouncement::Backstab: return LOCTEXT("Backstab", "Backstab");
			case EAnnouncement::StuckKill: return LOCTEXT("StuckKill", "Stuck grenade");
			case EAnnouncement::Streak: return LOCTEXT("Streak", "Streak");
			default: break;
			}
		}
		switch (Weapon)
		{
		case EWeaponKind::Rifle: return LOCTEXT("Rifle", "Body shot");
		case EWeaponKind::Grenade: return LOCTEXT("Grenade", "Grenade");
		case EWeaponKind::Rocket: return LOCTEXT("Rocket", "Rocket");
		case EWeaponKind::Melee: return LOCTEXT("Melee", "Melee");
		default: return LOCTEXT("OwnDoing", "Fell");
		}
	}

	const FKill* FindKill(TConstArrayView<FKill> Kills, float Time, bool bNext)
	{
		if (bNext)
		{
			return Kills.FindByPredicate([Time](const FKill& Kill) { return Kill.Time > Time; });
		}
		const int32 Index = Kills.FindLastByPredicate([Time](const FKill& Kill) { return Kill.Time < Time; });
		return Kills.IsValidIndex(Index) ? &Kills[Index] : nullptr;
	}

	float StepSpeed(float Speed, int32 Steps)
	{
		int32 Nearest = 0;
		for (int32 Index = 1; Index < UE_ARRAY_COUNT(Speeds); ++Index)
		{
			if (FMath::Abs(Speeds[Index] - Speed) < FMath::Abs(Speeds[Nearest] - Speed))
			{
				Nearest = Index;
			}
		}
		return Speeds[FMath::Clamp(Nearest + Steps, 0, int32(UE_ARRAY_COUNT(Speeds)) - 1)];
	}

	FText FormatSpeed(float Speed)
	{
		return FText::AsCultureInvariant(Speed < 1.f ? FString::Printf(TEXT("1/%dx"), FMath::RoundToInt(1.f / Speed)) : FString::Printf(TEXT("%dx"), FMath::RoundToInt(Speed)));
	}

	void FViewHistory::Add(const FRecordedView& View)
	{
		if (View.Time < 0.f || (!Views.IsEmpty() && View.Time == Views.Last().Time))
		{
			return;
		}
		if (!Views.IsEmpty() && (View.Time < Views.Last().Time || View.Time - Views.Last().Time > MaxGapSeconds || FVector::Dist(View.Eye, Views.Last().Eye) > MaxStepCm))
		{
			Views.Reset();
		}
		if (Views.Num() == MaxViews)
		{
			Views.RemoveAt(0, EAllowShrinking::No);
		}
		Views.Add(View);
	}

	bool FViewHistory::At(float Time, FVector& OutEye, FRotator& OutAim) const
	{
		if (Views.IsEmpty())
		{
			return false;
		}
		int32 After = Views.IndexOfByPredicate([Time](const FRecordedView& View) { return View.Time >= Time; });
		if (After == INDEX_NONE)
		{
			After = Views.Num() - 1;
		}
		const FRecordedView& To = Views[After];
		const FRecordedView& From = Views[FMath::Max(After - 1, 0)];
		const float Alpha = To.Time > From.Time ? FMath::Clamp((Time - From.Time) / (To.Time - From.Time), 0.f, 1.f) : 1.f;
		OutEye = FMath::Lerp(FVector(From.Eye), FVector(To.Eye), double(Alpha));
		// Along the great circle, as a sweep goes, and never rolling.
		OutAim = FQuat::Slerp(From.GetAim().Quaternion(), To.GetAim().Quaternion(), Alpha).GetForwardVector().Rotation();
		return true;
	}
}

#undef LOCTEXT_NAMESPACE

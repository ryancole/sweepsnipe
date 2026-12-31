// Copyright Epic Games, Inc. All Rights Reserved.

#include "Replay/MatchReplay.h"
#include "Algo/BinarySearch.h"
#include "Combat/VitalsComponent.h"
#include "Engine/DemoNetDriver.h"
#include "Engine/World.h"

#define LOCTEXT_NAMESPACE "SweepSnipeReplay"

namespace
{
	constexpr float Speeds[] = { 0.125f, 0.25f, 0.5f, 1.f, 2.f, 4.f };

	constexpr int32 MaxViews = 8;
	/** Further apart than this, there was a cut in between: they didn't move there. */
	constexpr float MaxGapSeconds = 0.25f;
	constexpr double MaxStepCm = 300.0;

	/** A suggested clip goes from this long before its first kill to this long after its last. */
	constexpr float BeforeKillSeconds = 5.f;
	constexpr float AfterKillSeconds = 3.f;
	constexpr int32 MaxSuggested = 5;

	/** How much a kill is worth showing. */
	int32 ScoreOf(const SweepSnipe::Replay::FKill& Kill)
	{
		return !Kill.Highlight ? 1 : *Kill.Highlight == EAnnouncement::Headshot || *Kill.Highlight == EAnnouncement::RocketKill ? 2 : 4;
	}
}

namespace SweepSnipe::Replay
{
	TOptional<float> GetRecordingTime(const UWorld& World)
	{
		const UDemoNetDriver* Recording = World.GetDemoNetDriver();
		return Recording && Recording->IsRecording() ? Recording->GetDemoCurrentTime() : TOptional<float>();
	}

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

	FString FKill::GetLabelName() const
	{
		if (Highlight)
		{
			switch (*Highlight)
			{
			case EAnnouncement::Headshot: return TEXT("Headshot");
			case EAnnouncement::RocketKill: return TEXT("Rocket");
			case EAnnouncement::LongShot: return TEXT("LongShot");
			case EAnnouncement::NoScope: return TEXT("NoScope");
			case EAnnouncement::Backstab: return TEXT("Backstab");
			case EAnnouncement::StuckKill: return TEXT("StuckKill");
			case EAnnouncement::Streak: return TEXT("Streak");
			default: break;
			}
		}
		switch (Weapon)
		{
		case EWeaponKind::Rifle: return TEXT("Rifle");
		case EWeaponKind::Grenade: return TEXT("Grenade");
		case EWeaponKind::Rocket: return TEXT("Rocket");
		case EWeaponKind::Melee: return TEXT("Melee");
		default: return TEXT("Fell");
		}
	}

	FText FKill::LabelText(const FString& Name)
	{
		static const TMap<FString, FText> Texts = {
			{ TEXT("Headshot"), LOCTEXT("Headshot", "Headshot") }, { TEXT("Rocket"), LOCTEXT("Rocket", "Rocket") }, { TEXT("LongShot"), LOCTEXT("LongShot", "Long shot") },
			{ TEXT("NoScope"), LOCTEXT("NoScope", "No scope") }, { TEXT("Backstab"), LOCTEXT("Backstab", "Backstab") }, { TEXT("StuckKill"), LOCTEXT("StuckKill", "Stuck grenade") },
			{ TEXT("Streak"), LOCTEXT("Streak", "Streak") }, { TEXT("Rifle"), LOCTEXT("Rifle", "Body shot") }, { TEXT("Grenade"), LOCTEXT("Grenade", "Grenade") },
			{ TEXT("Melee"), LOCTEXT("Melee", "Melee") }, { TEXT("Fell"), LOCTEXT("OwnDoing", "Fell") },
		};
		const FText* Text = Texts.Find(Name);
		return Text ? *Text : LOCTEXT("Clip", "Clip");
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

	bool SamplePath(TConstArrayView<FCameraPoint> Points, float Time, FVector& OutLocation, FRotator& OutRotation)
	{
		if (Points.IsEmpty())
		{
			return false;
		}
		const int32 After = Algo::UpperBoundBy(Points, Time, &FCameraPoint::Time);
		if (After == 0 || After == Points.Num())
		{
			const FCameraPoint& Nearest = Points[After == 0 ? 0 : After - 1];
			OutLocation = Nearest.Location;
			OutRotation = Nearest.Rotation;
			return true;
		}
		const FCameraPoint& From = Points[After - 1];
		const FCameraPoint& To = Points[After];
		const float Length = To.Time - From.Time;
		const float Alpha = Length > 0.f ? (Time - From.Time) / Length : 1.f;
		// Its velocity at a point is that between the ones beside it. At the ends it starts and stops gently.
		const auto Velocity = [Points](int32 Index)
		{
			if (Index == 0 || Index == Points.Num() - 1)
			{
				return FVector::ZeroVector;
			}
			return (Points[Index + 1].Location - Points[Index - 1].Location) / FMath::Max(Points[Index + 1].Time - Points[Index - 1].Time, UE_KINDA_SMALL_NUMBER);
		};
		OutLocation = FMath::CubicInterp(From.Location, Velocity(After - 1) * Length, To.Location, Velocity(After) * Length, Alpha);
		OutRotation = FQuat::Slerp(From.Rotation.Quaternion(), To.Rotation.Quaternion(), FMath::SmoothStep(0.f, 1.f, Alpha)).Rotator();
		OutRotation.Roll = 0.0;
		return true;
	}

	void FClip::SetStart(float Time, float Total)
	{
		Start = FMath::Clamp(Time, 0.f, FMath::Max(Total - MinSeconds, 0.f));
		if (End < Start + MinSeconds)
		{
			End = FMath::Min(Start + BeforeKillSeconds + AfterKillSeconds, Total);
		}
		End = FMath::Min(End, Start + MaxSeconds);
	}

	void FClip::SetEnd(float Time, float Total)
	{
		const bool bWasEmpty = IsEmpty();
		End = FMath::Clamp(Time, FMath::Min(MinSeconds, Total), Total);
		if (bWasEmpty || Start > End - MinSeconds)
		{
			Start = FMath::Max(End - BeforeKillSeconds - AfterKillSeconds, 0.f);
		}
		Start = FMath::Max(Start, End - MaxSeconds);
	}

	FString FClip::CameraToText() const
	{
		if (Camera != EReplayCamera::Free)
		{
			return FString::Printf(TEXT("%s:%d"), Camera == EReplayCamera::Eyes ? TEXT("eyes") : TEXT("behind"), Slot);
		}
		return TEXT("path:") + FString::JoinBy(Points, TEXT(";"), [](const FCameraPoint& Point)
		{
			return FString::Printf(TEXT("%d,%d,%d,%d,%.1f,%.1f"), FMath::RoundToInt(Point.Time * 1000.f), FMath::RoundToInt32(Point.Location.X), FMath::RoundToInt32(Point.Location.Y),
				FMath::RoundToInt32(Point.Location.Z), FRotator::NormalizeAxis(Point.Rotation.Yaw), FRotator::NormalizeAxis(Point.Rotation.Pitch));
		});
	}

	bool FClip::CameraFromText(const FString& Text)
	{
		FString Kind, Rest;
		if (!Text.Split(TEXT(":"), &Kind, &Rest))
		{
			return false;
		}
		if (Kind == TEXT("eyes") || Kind == TEXT("behind"))
		{
			if (Rest.Len() > 2 || !Rest.IsNumeric() || !FChar::IsDigit(Rest[0]))
			{
				return false;
			}
			Camera = Kind == TEXT("eyes") ? EReplayCamera::Eyes : EReplayCamera::Behind;
			Slot = FCString::Atoi(*Rest);
			Points.Reset();
			return true;
		}
		TArray<FString> Parts;
		Rest.ParseIntoArray(Parts, TEXT(";"));
		TArray<FCameraPoint> Read;
		for (const FString& Part : Parts)
		{
			TArray<FString> Numbers;
			Part.ParseIntoArray(Numbers, TEXT(","));
			if (Numbers.Num() != 6 || Numbers.ContainsByPredicate([](const FString& Number) { return !Number.IsNumeric(); }))
			{
				return false;
			}
			FCameraPoint& Point = Read.AddDefaulted_GetRef();
			Point.Time = FCString::Atoi(*Numbers[0]) / 1000.f;
			Point.Location = FVector(FCString::Atod(*Numbers[1]), FCString::Atod(*Numbers[2]), FCString::Atod(*Numbers[3]));
			Point.Rotation = FRotator(FCString::Atod(*Numbers[5]), FCString::Atod(*Numbers[4]), 0.0);
			if (Read.Num() > 1 && Point.Time <= Read[Read.Num() - 2].Time)
			{
				return false;
			}
		}
		if (Kind != TEXT("path") || Read.IsEmpty() || Read.Num() > MaxPoints)
		{
			return false;
		}
		Camera = EReplayCamera::Free;
		Points = MoveTemp(Read);
		return true;
	}

	TArray<FClip> SuggestClips(TConstArrayView<FKill> Kills, int32 Slot, float Total)
	{
		TArray<FClip> Clips;
		TArray<int32> Scores;
		for (const FKill& Kill : Kills)
		{
			if (Kill.Killer != Slot)
			{
				continue;
			}
			const float Start = FMath::Max(Kill.Time - BeforeKillSeconds, 0.f);
			const float End = FMath::Min(Kill.Time + AfterKillSeconds, Total);
			if (!Clips.IsEmpty() && Start <= Clips.Last().End && End - Clips.Last().Start <= FClip::MaxSeconds)
			{
				Clips.Last().End = End;
				Scores.Last() += ScoreOf(Kill);
			}
			else if (End - Start >= FClip::MinSeconds)
			{
				FClip& Clip = Clips.AddDefaulted_GetRef();
				Clip.Start = Start;
				Clip.End = End;
				Clip.Slot = Slot;
				Scores.Add(ScoreOf(Kill));
			}
		}
		// The worst goes first, and of two as good the later one.
		while (Clips.Num() > MaxSuggested)
		{
			int32 Worst = 0;
			for (int32 Index = 1; Index < Scores.Num(); ++Index)
			{
				Worst = Scores[Index] <= Scores[Worst] ? Index : Worst;
			}
			Clips.RemoveAt(Worst);
			Scores.RemoveAt(Worst);
		}
		for (FClip& Clip : Clips)
		{
			Clip.Label = LabelFor(Kills, Slot, Clip.Start, Clip.End);
		}
		return Clips;
	}

	FString LabelFor(TConstArrayView<FKill> Kills, int32 Slot, float Start, float End)
	{
		const FKill* Best = nullptr;
		int32 BestScore = 0;
		for (const FKill& Kill : Kills)
		{
			const int32 Score = ScoreOf(Kill) + (Kill.Killer == Slot ? 100 : 0);
			if (Kill.Time >= Start && Kill.Time <= End && Score > BestScore)
			{
				Best = &Kill;
				BestScore = Score;
			}
		}
		return Best ? Best->GetLabelName() : FString();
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

// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/HudMath.h"

using namespace SweepSnipe;

bool SweepSnipe::FindTrackerPosition(const FVector& Viewer, float ViewYawDegrees, const FVector& Target, float Range, FVector2f& OutPosition)
{
	const FVector Local = FRotator(0.f, ViewYawDegrees, 0.f).UnrotateVector(Target - Viewer);
	if (Range <= 0.f || Local.SizeSquared2D() > FMath::Square(double(Range)))
	{
		return false;
	}
	OutPosition = FVector2f(float(Local.Y), float(-Local.X)) / Range;
	return true;
}

void SweepSnipe::RankScores(TArray<FScoreLine>& Lines)
{
	TMap<int32, int32> TeamKills;
	for (const FScoreLine& Line : Lines)
	{
		TeamKills.FindOrAdd(Line.Team) += Line.Kills;
	}
	Lines.StableSort([&TeamKills](const FScoreLine& A, const FScoreLine& B)
	{
		if (A.Team != B.Team)
		{
			if (A.bFriendly != B.bFriendly)
			{
				return A.bFriendly;
			}
			return TeamKills[A.Team] != TeamKills[B.Team] ? TeamKills[A.Team] > TeamKills[B.Team] : A.Team < B.Team;
		}
		if (A.Kills != B.Kills)
		{
			return A.Kills > B.Kills;
		}
		if (A.Deaths != B.Deaths)
		{
			return A.Deaths < B.Deaths;
		}
		return A.Assists != B.Assists ? A.Assists > B.Assists : A.Name < B.Name;
	});
}

FString SweepSnipe::FormatKda(float Kda)
{
	const int32 Tenths = FMath::RoundToInt(Kda * 10.f);
	return FString::Printf(TEXT("%.1f"), Tenths / 10.0);
}

FString SweepSnipe::FormatClock(float Seconds)
{
	const int32 Whole = FMath::Max(0, FMath::FloorToInt(Seconds));
	return FString::Printf(TEXT("%d:%02d"), Whole / 60, Whole % 60);
}

FString SweepSnipe::FormatDistance(float DistanceCm)
{
	return DistanceCm < 0.f ? FString(TEXT("---")) : FString::Printf(TEXT("%dm"), FMath::RoundToInt(DistanceCm / 100.f));
}

FString SweepSnipe::FormatElevation(float PitchDegrees)
{
	// Rounded first, so a hair below level doesn't read -0.0.
	const int32 Tenths = FMath::RoundToInt(FRotator::NormalizeAxis(PitchDegrees) * 10.f);
	return FString::Printf(TEXT("%c%d.%d"), Tenths < 0 ? TEXT('-') : TEXT('+'), FMath::Abs(Tenths) / 10, FMath::Abs(Tenths) % 10);
}

float SweepSnipe::SpreadRadius(float SpreadDegrees, float HorizontalFovDegrees, float ScreenWidth)
{
	const float HalfFovTan = FMath::Tan(FMath::DegreesToRadians(HorizontalFovDegrees * 0.5f));
	return HalfFovTan > 0.f ? 0.5f * ScreenWidth * FMath::Tan(FMath::DegreesToRadians(SpreadDegrees)) / HalfFovTan : 0.f;
}

bool FShieldFlash::Update(float ShieldFraction, float LowFraction)
{
	if (ShieldFraction != LastFraction)
	{
		bRecharging = ShieldFraction > LastFraction;
		LastFraction = ShieldFraction;
	}
	return ShieldFraction < LowFraction && !bRecharging;
}

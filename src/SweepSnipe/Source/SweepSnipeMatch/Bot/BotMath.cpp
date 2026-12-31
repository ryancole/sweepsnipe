// Copyright Epic Games, Inc. All Rights Reserved.

#include "Bot/BotMath.h"

namespace SweepSnipe::Bots
{
	namespace
	{
		/** How quickly a view closes on its goal: the fraction left after a second is e^-this. */
		constexpr float TurnResponse = 12.f;

		/** A sweep starts and ends this many ticks from its middle, so the firing tick is all at full speed. */
		constexpr double SweepHalfTicks = 1.5;

		/** Below the first unscoped, below the second the first zoom level. */
		constexpr float ZoomDistancesCm[] = { 1800.f, 6000.f };

		/** Samples are kept for this long, and speed is judged over this long. */
		constexpr double TrackSeconds = 0.6;
		constexpr double SpeedSeconds = 0.12;
	}

	int32 BotsToKeep(int32 Wanted, int32 Humans, int32 MaxPlayers)
	{
		return FMath::Clamp(Wanted, 0, FMath::Max(MaxPlayers - Humans, 0));
	}

	TArray<int32> ShareBots(int32 Count, int32 MaxTeamSize)
	{
		TArray<int32> Bots = { 0, 0 };
		for (int32 Bot = 0; Bot < FMath::Min(Count, 2 * MaxTeamSize); ++Bot)
		{
			const int32 First = Bots[0] + 1; // With the human.
			++Bots[(First <= Bots[1] || Bots[1] >= MaxTeamSize) && Bots[0] < MaxTeamSize ? 0 : 1];
		}
		return Bots;
	}

	TArray<int32> ParseTeamBots(const FString& Text, int32 MaxTeamSize)
	{
		FString First, Second;
		if (!Text.Split(TEXT("v"), &First, &Second, ESearchCase::IgnoreCase))
		{
			return ShareBots(FCString::Atoi(*Text), MaxTeamSize);
		}
		return { FMath::Clamp(FCString::Atoi(*First), 0, MaxTeamSize), FMath::Clamp(FCString::Atoi(*Second), 0, MaxTeamSize) };
	}

	bool ParseDifficulty(const FString& Text, EBotDifficulty& Out)
	{
		const int64 Value = StaticEnum<EBotDifficulty>()->GetValueByNameString(Text.TrimStartAndEnd());
		if (Text.IsEmpty() || Value == INDEX_NONE || Value > int64(EBotDifficulty::Hard))
		{
			return false;
		}
		Out = EBotDifficulty(Value);
		return true;
	}

	FRotator OffsetAim(const FVector& Direction, float RightDegrees, float UpDegrees)
	{
		FRotator Aim = Direction.Rotation();
		Aim.Pitch = FMath::Clamp(Aim.Pitch + UpDegrees, -89.0, 89.0);
		Aim.Yaw += RightDegrees / FMath::Max(FMath::Cos(FMath::DegreesToRadians(Aim.Pitch)), 0.05);
		return Aim;
	}

	FRotator TurnToward(const FRotator& From, const FRotator& OldGoal, const FRotator& Goal, float MaxDegreesPerSecond, float DeltaSeconds)
	{
		const FRotator Left = (From - OldGoal).GetNormalized();
		const float Size = float(FMath::Sqrt(FMath::Square(Left.Yaw) + FMath::Square(Left.Pitch)));
		const float Close = FMath::Min(Size * (1.f - FMath::Exp(-TurnResponse * DeltaSeconds)), MaxDegreesPerSecond * DeltaSeconds);
		const double Kept = Size > UE_KINDA_SMALL_NUMBER ? 1.0 - Close / Size : 0.0;
		return FRotator(FMath::Clamp(FRotator::NormalizeAxis(Goal.Pitch + Left.Pitch * Kept), -89.0, 89.0), Goal.Yaw + Left.Yaw * Kept, 0.0);
	}

	float AngleBetween(const FRotator& A, const FRotator& B)
	{
		return float(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(A.Vector(), B.Vector()), -1.0, 1.0))));
	}

	int32 ZoomFor(float DistanceCm, int32 NumLevels)
	{
		int32 Zoom = 0;
		for (const float Limit : ZoomDistancesCm)
		{
			Zoom += DistanceCm > Limit ? 1 : 0;
		}
		return FMath::Min(Zoom, NumLevels);
	}

	bool LaunchPitch(float Horizontal, float Height, float Speed, float Gravity, float& OutDegrees)
	{
		const double V2 = double(Speed) * Speed;
		const double Root = V2 * V2 - Gravity * (Gravity * double(Horizontal) * Horizontal + 2.0 * Height * V2);
		if (Root < 0.0 || Horizontal <= 0.f || Gravity <= 0.f)
		{
			return false;
		}
		OutDegrees = float(FMath::RadiansToDegrees(FMath::Atan2(V2 - FMath::Sqrt(Root), double(Gravity) * Horizontal)));
		return true;
	}

	FSweepPlan FSweepPlan::Make(double Now, double TickSeconds, float DegreesPerTick, float Side, float TimingErrorSeconds)
	{
		FSweepPlan Plan;
		Plan.Side = Side;
		Plan.HalfSeconds = SweepHalfTicks * TickSeconds;
		Plan.HalfWidth = float(SweepHalfTicks) * DegreesPerTick;
		// The middle of the first tick that leaves time for the first half.
		Plan.PressTick = FMath::CeilToInt64((Now + Plan.HalfSeconds) / TickSeconds - 0.5);
		Plan.CrossTime = (Plan.PressTick + 0.5) * TickSeconds + TimingErrorSeconds;
		return Plan;
	}

	float FSweepPlan::OffsetAt(double Time) const
	{
		return Side * HalfWidth * float(FMath::Clamp((Time - CrossTime) / HalfSeconds, -1.0, 1.0));
	}

	void FTrackedPoint::Add(double Time, const FVector& Position)
	{
		if (Samples.IsEmpty() || Time > Samples.Last().Time)
		{
			Samples.Add({ Time, Position });
		}
		while (Samples.Num() > 2 && Samples[1].Time < Time - TrackSeconds)
		{
			Samples.RemoveAt(0, EAllowShrinking::No);
		}
	}

	FVector FTrackedPoint::At(double Time) const
	{
		for (int32 Index = Samples.Num() - 1; Index > 0; --Index)
		{
			const FSample& Before = Samples[Index - 1];
			const FSample& After = Samples[Index];
			if (Time >= Before.Time)
			{
				return FMath::Lerp(Before.Position, After.Position, FMath::Clamp((Time - Before.Time) / (After.Time - Before.Time), 0.0, 1.0));
			}
		}
		return Samples.IsEmpty() ? FVector::ZeroVector : Samples[0].Position;
	}

	FVector FTrackedPoint::Predict(double Time, float LagSeconds) const
	{
		if (Samples.IsEmpty())
		{
			return FVector::ZeroVector;
		}
		const double Seen = FMath::Max(Time - LagSeconds, Samples[0].Time);
		const double Earlier = FMath::Max(Seen - SpeedSeconds, Samples[0].Time);
		const FVector Position = At(Seen);
		const FVector Velocity = Seen > Earlier ? (Position - At(Earlier)) / (Seen - Earlier) : FVector::ZeroVector;
		return Position + Velocity * (Time - Seen);
	}
}

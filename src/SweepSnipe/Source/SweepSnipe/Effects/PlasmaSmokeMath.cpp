// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/PlasmaSmokeMath.h"

namespace SweepSnipe::PlasmaSmoke
{
	namespace
	{
		/** Different looks to pick from. */
		constexpr int32 Shapes = 32;
		/** Share of its life a puff takes to appear. */
		constexpr float FadeIn = 0.08f;

		float Travel(const FPuff& Puff, float Age)
		{
			return Puff.Drag > UE_KINDA_SMALL_NUMBER ? (1.f - FMath::Exp(-Puff.Drag * Age)) / Puff.Drag : Age;
		}

		FLinearColor Scaled(const FLinearColor& Color, float Scale)
		{
			return FLinearColor(Color.R * Scale, Color.G * Scale, Color.B * Scale);
		}
	}

	FPuffState Evaluate(const FPuff& Puff, float Time)
	{
		FPuffState State;
		const float Age = Time - Puff.BirthTime;
		if (Age < 0.f || Age >= Puff.Lifetime)
		{
			return State;
		}
		const float Life = Age / Puff.Lifetime;
		State.Position = Puff.Position + Puff.Velocity * Travel(Puff, Age) + FVector3f(0.f, 0.f, Puff.Rise * Age);
		// Bursts outward, then swells slowly.
		State.Radius = FMath::Lerp(Puff.StartRadius, Puff.EndRadius, 1.f - FMath::Square(1.f - Life));
		State.Angle = Puff.Angle + Puff.Spin * Age;
		State.Color = FMath::Lerp(Puff.StartColor, Puff.EndColor, FMath::Sqrt(Life));
		State.Opacity = Puff.Opacity * FMath::Min(1.f, Life / FadeIn) * FMath::Pow(1.f - Life, 1.3f);
		return State;
	}

	FBox3f Reach(const FPuff& Puff)
	{
		// The two motions run at different paces, so it can go up and then come down: allow for each without the other.
		const FVector3f Thrown = Puff.Velocity * Travel(Puff, Puff.Lifetime);
		const FVector3f Risen(0.f, 0.f, Puff.Rise * Puff.Lifetime);
		FBox3f Box(ForceInit);
		Box += Puff.Position;
		Box += Puff.Position + Thrown;
		Box += Puff.Position + Risen;
		Box += Puff.Position + Thrown + Risen;
		return Box.ExpandBy(FMath::Max(Puff.StartRadius, Puff.EndRadius) * UE_SQRT_2);
	}

	TArray<FPuff> BuildExplosion(float Radius, float Seconds, const FLinearColor& Color, FRandomStream& Random)
	{
		constexpr int32 Billows = 44;
		constexpr int32 Sparks = 36;
		const FLinearColor Hot = FMath::Lerp(Color, FLinearColor::White, 0.3f);

		TArray<FPuff> Puffs;
		Puffs.Reserve(Billows + Sparks + 1);

		FPuff& Flash = Puffs.AddDefaulted_GetRef();
		Flash.Lifetime = 0.16f;
		Flash.StartRadius = 0.5f * Radius;
		Flash.EndRadius = 1.1f * Radius;
		Flash.StartColor = FLinearColor::White;
		Flash.EndColor = Hot;

		for (int32 Index = 0; Index < Billows; ++Index)
		{
			FPuff& Puff = Puffs.AddDefaulted_GetRef();
			FVector3f Direction(Random.GetUnitVector());
			Direction.Z = FMath::Abs(Direction.Z) * 0.9f - 0.15f; // It usually goes off on the ground.
			Puff.Drag = 4.5f;
			// Drag stops it this far out: evenly spread through the cloud's volume.
			Puff.Velocity = Direction * Radius * 0.72f * FMath::Pow(Random.FRandRange(0.05f, 1.f), 1.f / 3.f) * Puff.Drag;
			Puff.Rise = Random.FRandRange(0.03f, 0.12f) * Radius;
			Puff.Lifetime = Seconds * Random.FRandRange(0.55f, 1.f);
			Puff.StartRadius = Radius * Random.FRandRange(0.1f, 0.18f);
			Puff.EndRadius = Radius * Random.FRandRange(0.38f, 0.6f);
			Puff.Angle = Random.FRandRange(0.f, UE_TWO_PI);
			Puff.Spin = Random.FRandRange(-0.7f, 0.7f);
			Puff.StartColor = FMath::Lerp(Color, Hot, Random.FRand());
			Puff.EndColor = Scaled(Color, Random.FRandRange(0.08f, 0.3f));
			Puff.Opacity = Random.FRandRange(0.65f, 0.95f);
			Puff.Shape = Random.RandRange(0, Shapes - 1);
		}

		for (int32 Index = 0; Index < Sparks; ++Index)
		{
			FPuff& Spark = Puffs.AddDefaulted_GetRef();
			FVector3f Direction(Random.GetUnitVector());
			Direction.Z = FMath::Abs(Direction.Z);
			Spark.Drag = 2.5f;
			Spark.Velocity = Direction * Radius * Random.FRandRange(0.8f, 1.5f) * Spark.Drag;
			Spark.Rise = -0.35f * Radius;
			Spark.Lifetime = Random.FRandRange(0.3f, 0.75f);
			Spark.StartRadius = Radius * Random.FRandRange(0.02f, 0.04f);
			Spark.EndRadius = Spark.StartRadius * 0.4f;
			Spark.StartColor = Hot;
			Spark.EndColor = Color;
			Spark.Shape = Random.RandRange(0, Shapes - 1);
		}
		return Puffs;
	}

	FPuff MakeTrailPuff(const FVector3f& Position, const FVector3f& Direction, float Seconds, float Thickness, float Time, FRandomStream& Random)
	{
		FPuff Puff;
		const FVector3f Aside(Random.GetUnitVector());
		Puff.Position = Position + Aside * 3.f;
		Puff.Velocity = Aside * Random.FRandRange(15.f, 50.f) - Direction * Random.FRandRange(50.f, 200.f);
		Puff.Drag = 3.f;
		Puff.Rise = Random.FRandRange(4.f, 16.f);
		Puff.BirthTime = Time;
		Puff.Lifetime = Seconds * Random.FRandRange(0.6f, 1.f) * FMath::Lerp(0.5f, 1.f, Thickness);
		Puff.StartRadius = Random.FRandRange(13.f, 18.f) * Thickness;
		Puff.EndRadius = Random.FRandRange(42.f, 62.f) * Thickness;
		Puff.Angle = Random.FRandRange(0.f, UE_TWO_PI);
		Puff.Spin = Random.FRandRange(-0.6f, 0.6f);
		const float Grey = Random.FRandRange(0.3f, 0.42f);
		Puff.StartColor = FLinearColor(Grey * 1.5f, Grey * 1.2f, Grey);
		Puff.EndColor = FLinearColor(Grey, Grey, Grey * 1.03f);
		Puff.Opacity = Random.FRandRange(0.55f, 0.8f) * FMath::Lerp(0.5f, 1.f, Thickness);
		Puff.Shape = Random.RandRange(0, Shapes - 1);
		return Puff;
	}

	TArray<FPuff> BuildMuzzleFlash(const FVector3f& Direction, float Speed, FRandomStream& Random)
	{
		constexpr int32 Count = 10;
		TArray<FPuff> Puffs;
		Puffs.Reserve(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FPuff& Fire = Puffs.AddDefaulted_GetRef();
			Fire.Velocity = (Direction + FVector3f(Random.GetUnitVector()) * 0.12f) * Random.FRandRange(0.18f, 1.f) * Speed;
			Fire.Drag = 14.f;
			Fire.Lifetime = Random.FRandRange(0.04f, 0.09f);
			Fire.StartRadius = 4.f;
			Fire.EndRadius = Random.FRandRange(8.f, 15.f);
			Fire.Angle = Random.FRandRange(0.f, UE_TWO_PI);
			Fire.Spin = Random.FRandRange(-2.f, 2.f);
			Fire.StartColor = FLinearColor(1.f, 0.75f, 0.4f);
			Fire.EndColor = FLinearColor(0.9f, 0.25f, 0.04f);
			Fire.Opacity = 0.9f;
			Fire.Shape = Random.RandRange(0, Shapes - 1);
		}
		return Puffs;
	}

	TArray<FPuff> BuildBackblast(const FVector3f& Direction, FRandomStream& Random)
	{
		constexpr int32 Count = 14;
		TArray<FPuff> Puffs;
		Puffs.Reserve(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			// Out of the back of the tubes, over the shoulder: well behind the shooter's eye.
			FPuff& Puff = Puffs.Add_GetRef(MakeTrailPuff(Direction * -170.f, Direction, 0.9f, 1.f, 0.f, Random));
			Puff.Velocity = (-Direction + FVector3f(Random.GetUnitVector()) * 0.35f) * Random.FRandRange(200.f, 900.f);
			Puff.Drag = 4.f;
			Puff.EndRadius *= 1.4f;
		}
		return Puffs;
	}

	FPuff MakeWisp(const FVector3f& Position, float GrenadeRadius, const FLinearColor& Color, float Time, FRandomStream& Random)
	{
		FPuff Wisp;
		const FVector3f Direction(Random.GetUnitVector());
		Wisp.Position = Position + Direction * GrenadeRadius * 0.7f;
		Wisp.Velocity = Direction * GrenadeRadius * Random.FRandRange(1.f, 4.f);
		Wisp.Rise = GrenadeRadius * Random.FRandRange(1.f, 4.f);
		Wisp.BirthTime = Time;
		Wisp.Lifetime = Random.FRandRange(0.25f, 0.6f);
		Wisp.StartRadius = GrenadeRadius * Random.FRandRange(0.5f, 0.8f);
		Wisp.EndRadius = GrenadeRadius * Random.FRandRange(1.f, 1.7f);
		Wisp.Angle = Random.FRandRange(0.f, UE_TWO_PI);
		Wisp.Spin = Random.FRandRange(-2.f, 2.f);
		Wisp.StartColor = FMath::Lerp(Color, FLinearColor::White, Random.FRandRange(0.f, 0.15f));
		Wisp.EndColor = Scaled(Color, 0.4f);
		Wisp.Opacity = Random.FRandRange(0.3f, 0.6f);
		Wisp.Shape = Random.RandRange(0, Shapes - 1);
		return Wisp;
	}
}

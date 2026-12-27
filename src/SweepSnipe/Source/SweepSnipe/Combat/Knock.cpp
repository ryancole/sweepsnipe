// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/Knock.h"
#include "Combat/Explosion.h"
#include "Combat/MeleeMath.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Settings/SweepSnipeSettings.h"
#include "Weapons/ItemPickup.h"
#include "Weapons/StickyGrenade.h"

namespace SweepSnipe::Knock
{
	namespace
	{
		/** Off the ground, as a share of the speed along it, and of the speed into it. */
		constexpr double HopAlong = 0.35;
		constexpr double HopBack = 0.4;

		/** Explosions and blows land this far under the middle, so things tumble. */
		const FVector UnderMiddle(0.0, 0.0, -3.0);
	}

	FVector VelocityFrom(const FVector& Impulse, float MassKg, float MaxSpeed, bool bOnGround)
	{
		FVector Velocity = (Impulse / FMath::Max(MassKg, 0.01f)).GetClampedToMaxSize(MaxSpeed);
		if (bOnGround)
		{
			Velocity.Z = FMath::Max3(Velocity.Z, -Velocity.Z * HopBack, Velocity.Size2D() * HopAlong);
		}
		return Velocity.GetClampedToMaxSize(MaxSpeed);
	}

	FVector BlastImpulse(const FVector& Center, float Radius, float Strength, const FVector& Point)
	{
		const FVector Away = Point - Center;
		const double Distance = Away.Size();
		return Distance < Radius ? Away.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector) * Strength * (1.0 - Distance / Radius) : FVector::ZeroVector;
	}

	void PushAlongPath(UWorld& World, TConstArrayView<FVector> Path)
	{
		const float Strength = USweepSnipeSettings::Get().ShotImpulse;
		const auto PushFirst = [Path, Strength](auto& Item)
		{
			// Once per bullet, even if it bounces back through.
			for (int32 Index = 0; Index + 1 < Path.Num(); ++Index)
			{
				FVector At;
				if (Item.IsOnLine(Path[Index], Path[Index + 1], At))
				{
					Item.Push((Path[Index + 1] - Path[Index]).GetSafeNormal() * Strength, At);
					return;
				}
			}
		};
		for (TActorIterator<AItemPickup> It(&World); It; ++It)
		{
			PushFirst(**It);
		}
		for (TActorIterator<AStickyGrenade> It(&World); It; ++It)
		{
			PushFirst(**It);
		}
	}

	void PushFromBlast(UWorld& World, const FVector& Center, float Radius, float Strength)
	{
		const auto Push = [&World, &Center, Radius, Strength](auto& Item)
		{
			const FVector Middle = Item.GetMiddle();
			const FVector Impulse = BlastImpulse(Center, Radius, Strength, Middle);
			if (!Impulse.IsZero() && Explosions::IsExposed(World, Center, Middle))
			{
				Item.Push(Impulse, Middle + UnderMiddle);
			}
		};
		for (TActorIterator<AItemPickup> It(&World); It; ++It)
		{
			Push(**It);
		}
		for (TActorIterator<AStickyGrenade> It(&World); It; ++It)
		{
			Push(**It);
		}
	}

	void PushFromMelee(UWorld& World, const Ballistics::FAimSample& View)
	{
		const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
		const auto Push = [&World, &View, &Settings](auto& Item)
		{
			const FVector Middle = Item.GetMiddle();
			if (Melee::IsInReach(View, Middle, Settings.MeleeItemReachCm, Settings.MeleeAngleDegrees) && Explosions::IsExposed(World, View.Origin, Middle))
			{
				Item.Push((Middle - View.Origin).GetSafeNormal() * Settings.MeleeImpulse, Middle + UnderMiddle);
			}
		};
		for (TActorIterator<AItemPickup> It(&World); It; ++It)
		{
			Push(**It);
		}
		for (TActorIterator<AStickyGrenade> It(&World); It; ++It)
		{
			Push(**It);
		}
	}
}

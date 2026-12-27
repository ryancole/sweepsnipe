// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/RocketMath.h"
#include "Settings/SweepSnipeSettings.h"

namespace SweepSnipe::Rockets
{
	using namespace Ballistics;

	FRocketParams FRocketParams::FromSettings(const USweepSnipeSettings& Settings)
	{
		FRocketParams Params;
		Params.Radius = Settings.RocketRadiusCm;
		Params.StartSpeed = Settings.WuToCm(Settings.RocketStartSpeedWU);
		Params.Acceleration = Settings.WuToCm(Settings.RocketAccelerationWU);
		Params.TopSpeed = Settings.WuToCm(Settings.RocketTopSpeedWU);
		Params.Gravity = Settings.RocketGravity;
		Params.MaxRange = Settings.WuToCm(Settings.RocketMaxRangeWU);
		Params.BlastRadius = Settings.WuToCm(Settings.RocketBlastRadiusWU);
		Params.MaxDamage = Settings.RocketMaxDamage;
		Params.EdgeDamage = Settings.RocketEdgeDamage;
		Params.KnockSpeed = Settings.RocketKnockSpeed;
		return Params;
	}

	EStepEvent Step(FRocketBody& Body, float DeltaSeconds, const FRocketParams& Params, TConstArrayView<FSectionCapsule> Capsules, Grenades::FSweepWorldFn SweepWorld)
	{
		if (!Body.bTumbling)
		{
			const float Speed = Body.Velocity.Size();
			if (Speed < Params.TopSpeed)
			{
				Body.Velocity = Body.Velocity.GetSafeNormal() * FMath::Min(Speed + Params.Acceleration * DeltaSeconds, Params.TopSpeed);
			}
		}
		Body.Velocity.Z -= (Body.bTumbling ? Params.TumbleGravity : Params.Gravity) * DeltaSeconds;

		const float Left = Params.MaxRange - Body.DistanceTravelled;
		const float Length = FMath::Min(float(Body.Velocity.Size()) * DeltaSeconds, Left);
		if (Length <= UE_KINDA_SMALL_NUMBER)
		{
			return Left <= UE_KINDA_SMALL_NUMBER ? EStepEvent::Expired : EStepEvent::None;
		}
		const FVector Direction = Body.Velocity.GetSafeNormal();
		const FVector End = Body.Position + Direction * Length;

		// A ball meeting a capsule is a point meeting a fatter capsule.
		TArray<FSectionCapsule> Fattened(Capsules);
		for (FSectionCapsule& Capsule : Fattened)
		{
			Capsule.Radius += Params.Radius;
		}
		FWorldHit World;
		const bool bWorld = SweepWorld(Body.Position, End, World);
		const TArray<FSectionHit> Sections = ResolveRay(Body.Position, Direction, bWorld ? World.Distance : Length, Fattened);
		if (Sections.Num() > 0)
		{
			Body.Position = Sections[0].Location;
			return EStepEvent::HitSection;
		}
		if (bWorld)
		{
			Body.Position = World.Location;
			return EStepEvent::HitWorld;
		}
		Body.Position = End;
		Body.DistanceTravelled += Length;
		return Body.DistanceTravelled >= Params.MaxRange - UE_KINDA_SMALL_NUMBER ? EStepEvent::Expired : EStepEvent::None;
	}

	bool Knock(FRocketBody& Body, const FVector& Center, float ExplosionRadius, const FRocketParams& Params)
	{
		const FVector Away = Body.Position - Center;
		const float Distance = Away.Size();
		if (Distance >= ExplosionRadius)
		{
			return false;
		}
		Body.Velocity += Away.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector) * Params.KnockSpeed * (1.f - Distance / ExplosionRadius);
		Body.bTumbling = true;
		return true;
	}

	Grenades::FBlast BlastAt(float Distance, const FRocketParams& Params)
	{
		Grenades::FBlast Blast;
		if (Distance <= Params.BlastRadius && Params.BlastRadius > 0.f)
		{
			Blast.Damage = FMath::Lerp(Params.MaxDamage, Params.EdgeDamage, Distance / Params.BlastRadius);
		}
		return Blast;
	}

	float FlightSeconds(float Distance, const FRocketParams& Params)
	{
		if (Params.TopSpeed <= 0.f)
		{
			return 0.f;
		}
		const float SpeedUp = Params.Acceleration > 0.f ? FMath::Max(Params.TopSpeed - Params.StartSpeed, 0.f) / Params.Acceleration : 0.f;
		const float SpeedUpDistance = 0.5f * (Params.StartSpeed + Params.TopSpeed) * SpeedUp;
		if (SpeedUp > 0.f && Distance < SpeedUpDistance)
		{
			return (FMath::Sqrt(FMath::Square(Params.StartSpeed) + 2.f * Params.Acceleration * Distance) - Params.StartSpeed) / Params.Acceleration;
		}
		return SpeedUp + (Distance - SpeedUpDistance) / Params.TopSpeed;
	}
}

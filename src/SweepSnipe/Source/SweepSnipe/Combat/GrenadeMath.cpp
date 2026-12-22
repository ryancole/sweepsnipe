// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/GrenadeMath.h"
#include "Settings/SweepSnipeSettings.h"

namespace SweepSnipe::Grenades
{
	using namespace Ballistics;

	namespace
	{
		/** Meeting a surface slower than this, a grenade slides instead of bouncing. Must exceed one tick of gravity. */
		constexpr float MinBounceSpeed = 60.f;
		/** Slower than this on the ground, it stops. */
		constexpr float RestSpeed = 20.f;
		/** The steepest ground it can stop on, as the normal's Z (about 45 degrees). */
		constexpr float MinRestNormalZ = 0.7f;
		/** Surfaces it can touch in one tick. */
		constexpr int32 MaxContacts = 4;
		/** Kept clear of a surface after touching it, so the next sweep doesn't start inside. */
		constexpr float ContactGap = 0.1f;
		/** Magnetism only pulls toward sections within 45 degrees of the way it's going, not ones it's passing beside, such as someone standing next to the thrower. */
		constexpr float MinMagnetismCosine = 0.7071f;
	}

	FGrenadeParams FGrenadeParams::FromSettings(const USweepSnipeSettings& Settings)
	{
		FGrenadeParams Params;
		Params.Radius = Settings.GrenadeRadiusCm;
		Params.Gravity = Settings.GrenadeGravity;
		Params.Bounciness = Settings.GrenadeBounciness;
		Params.Friction = Settings.GrenadeFriction;
		Params.MagnetismRange = Settings.WuToCm(Settings.GrenadeMagnetismRangeWU);
		Params.MagnetismDegreesPerSecond = Settings.GrenadeMagnetismDegreesPerSecond;
		Params.KillRadius = Settings.WuToCm(Settings.GrenadeKillRadiusWU);
		Params.DamageRadius = Settings.WuToCm(Settings.GrenadeDamageRadiusWU);
		Params.MaxDamage = Settings.GrenadeMaxDamage;
		return Params;
	}

	FVector Bounce(const FVector& Velocity, const FVector& Normal, const FGrenadeParams& Params, bool& bOutBounced)
	{
		const float Into = -FVector::DotProduct(Velocity, Normal);
		bOutBounced = Into > MinBounceSpeed;
		if (Into <= 0.f)
		{
			return Velocity;
		}
		const FVector Along = (Velocity + Normal * Into) * (1.f - Params.Friction);
		return bOutBounced ? Along + Normal * Into * Params.Bounciness : Along;
	}

	FVector Attract(const FGrenadeBody& Body, float DeltaSeconds, const FGrenadeParams& Params, TConstArrayView<FSectionCapsule> Capsules)
	{
		const float MaxDegrees = Params.MagnetismDegreesPerSecond * DeltaSeconds;
		const float Speed = Body.Velocity.Size();
		if (MaxDegrees <= 0.f || Speed < UE_KINDA_SMALL_NUMBER)
		{
			return Body.Velocity;
		}

		const FVector Direction = Body.Velocity / Speed;
		float Nearest = Params.MagnetismRange;
		FVector ToTarget = FVector::ZeroVector;
		for (const FSectionCapsule& Capsule : Capsules)
		{
			const float Distance = DistanceToCapsule(Body.Position, Capsule);
			const FVector To = FMath::ClosestPointOnSegment(Body.Position, Capsule.A, Capsule.B) - Body.Position;
			if (Distance < Nearest && FVector::DotProduct(To.GetSafeNormal(), Direction) >= MinMagnetismCosine)
			{
				Nearest = Distance;
				ToTarget = To;
			}
		}
		if (ToTarget.IsNearlyZero())
		{
			return Body.Velocity;
		}

		const FQuat Turn = FQuat::FindBetweenNormals(Direction, ToTarget.GetSafeNormal());
		const float Angle = FMath::RadiansToDegrees(Turn.GetAngle());
		const float Fraction = Angle > MaxDegrees ? MaxDegrees / Angle : 1.f;
		return FQuat::Slerp(FQuat::Identity, Turn, Fraction).RotateVector(Direction) * Speed;
	}

	FStepResult Step(FGrenadeBody& Body, float DeltaSeconds, const FGrenadeParams& Params, TConstArrayView<FSectionCapsule> Capsules, FSweepWorldFn SweepWorld)
	{
		FStepResult Result;
		Body.Velocity.Z -= Params.Gravity * DeltaSeconds;
		Body.Velocity = Attract(Body, DeltaSeconds, Params, Capsules);

		// A ball meeting a capsule is a point meeting a fatter capsule.
		TArray<FSectionCapsule> Fattened(Capsules);
		for (FSectionCapsule& Capsule : Fattened)
		{
			Capsule.Radius += Params.Radius;
		}

		float TimeLeft = DeltaSeconds;
		for (int32 Contact = 0; Contact < MaxContacts && TimeLeft > UE_KINDA_SMALL_NUMBER; ++Contact)
		{
			const float Length = Body.Velocity.Size() * TimeLeft;
			if (Length < UE_KINDA_SMALL_NUMBER)
			{
				break;
			}
			const FVector Direction = Body.Velocity.GetSafeNormal();
			const FVector End = Body.Position + Direction * Length;

			FWorldHit World;
			const bool bWorld = SweepWorld(Body.Position, End, World);
			const TArray<FSectionHit> Sections = ResolveRay(Body.Position, Direction, bWorld ? World.Distance : Length, Fattened);
			if (Sections.Num() > 0)
			{
				Body.Position = Sections[0].Location;
				Result.Event = EStepEvent::HitSection;
				Result.CapsuleIndex = Sections[0].CapsuleIndex;
				return Result;
			}
			if (!bWorld)
			{
				Body.Position = End;
				break;
			}

			Body.Position = World.Location + World.Normal * ContactGap;
			TimeLeft *= 1.f - FMath::Clamp(World.Distance / Length, 0.f, 1.f);
			bool bBounced = false;
			Body.Velocity = Bounce(Body.Velocity, World.Normal, Params, bBounced);
			if (bBounced)
			{
				Result.Event = EStepEvent::Bounced;
			}
			else if (World.Normal.Z >= MinRestNormalZ && Body.Velocity.Size() < RestSpeed)
			{
				Body.Velocity = FVector::ZeroVector;
				Result.Event = EStepEvent::Rested;
				return Result;
			}
		}
		return Result;
	}

	FVector ThrowDirection(const FRotator& Aim, float PitchDegrees)
	{
		const float Pitch = FRotator::NormalizeAxis(Aim.Pitch);
		return FRotator(FMath::Min(Pitch + PitchDegrees, FMath::Max(Pitch, 89.f)), Aim.Yaw, 0.f).Vector();
	}

	float DistanceToCapsule(const FVector& Point, const FSectionCapsule& Capsule)
	{
		return FMath::Max(0.f, float(FMath::PointDistToSegment(Point, Capsule.A, Capsule.B)) - Capsule.Radius);
	}

	FVector AgainstCapsule(const FVector& Point, float Radius, const FSectionCapsule& Capsule)
	{
		const FVector Axis = FMath::ClosestPointOnSegment(Point, Capsule.A, Capsule.B);
		return Axis + (Point - Axis).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector) * (Capsule.Radius + Radius);
	}

	FBlast BlastAt(float Distance, const FGrenadeParams& Params)
	{
		FBlast Blast;
		if (Distance <= Params.KillRadius)
		{
			Blast.bLethal = true;
			Blast.Damage = Params.MaxDamage;
		}
		else if (Distance < Params.DamageRadius)
		{
			Blast.Damage = Params.MaxDamage * (Params.DamageRadius - Distance) / (Params.DamageRadius - Params.KillRadius);
		}
		return Blast;
	}
}

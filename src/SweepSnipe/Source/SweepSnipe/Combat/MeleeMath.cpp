// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/MeleeMath.h"

namespace SweepSnipe::Melee
{
	TOptional<FReached> FindTarget(const Ballistics::FAimSample& View, float Reach, float HalfAngleDegrees,
		TConstArrayView<Ballistics::FSectionCapsule> Capsules, Ballistics::FOcclusionFn IsOccluded)
	{
		TArray<FReached> InReach;
		for (const Ballistics::FSectionCapsule& Capsule : Capsules)
		{
			// The part of it nearest to the line of the attack.
			float AlongAim = 0.f;
			float AlongCapsule = 0.f;
			Ballistics::SegmentSegmentDistanceSquared(View.Origin, View.Origin + View.Direction * (Reach + Capsule.Radius), Capsule.A, Capsule.B, AlongAim, AlongCapsule);
			const FVector ToAxis = FMath::Lerp(Capsule.A, Capsule.B, double(AlongCapsule)) - View.Origin;
			const float AxisDistance = float(ToAxis.Size());

			FReached Reached;
			Reached.TargetIndex = Capsule.TargetIndex;
			Reached.Distance = FMath::Max(AxisDistance - Capsule.Radius, 0.f);
			if (Reached.Distance > Reach)
			{
				continue;
			}
			if (AxisDistance > Capsule.Radius) // Else the eye is inside it.
			{
				const float ToMiddle = float(FMath::Acos(FMath::Clamp(FVector::DotProduct(ToAxis / AxisDistance, View.Direction), -1.0, 1.0)));
				const float ToEdge = ToMiddle - FMath::Asin(Capsule.Radius / AxisDistance);
				if (FMath::RadiansToDegrees(ToEdge) > HalfAngleDegrees)
				{
					continue;
				}
			}
			Reached.Location = View.Origin + ToAxis.GetSafeNormal() * Reached.Distance;
			InReach.Add(Reached);
		}
		InReach.StableSort([](const FReached& A, const FReached& B) { return A.Distance < B.Distance; });
		for (const FReached& Reached : InReach)
		{
			if (!IsOccluded(View.Origin, Reached.Location))
			{
				return Reached;
			}
		}
		return {};
	}

	bool IsInReach(const Ballistics::FAimSample& View, const FVector& Point, float Reach, float HalfAngleDegrees)
	{
		const FVector Toward = Point - View.Origin;
		const double Distance = Toward.Size();
		return Distance <= Reach && FVector::DotProduct(Toward, View.Direction) >= Distance * FMath::Cos(FMath::DegreesToRadians(double(HalfAngleDegrees)));
	}

	bool IsFromBehind(const FVector& Direction, const FVector& Facing, float HalfAngleDegrees)
	{
		const FVector Attack = Direction.GetSafeNormal2D();
		const FVector Front = Facing.GetSafeNormal2D();
		return !Attack.IsZero() && !Front.IsZero() && FVector::DotProduct(Attack, Front) >= FMath::Cos(FMath::DegreesToRadians(double(HalfAngleDegrees)));
	}
}

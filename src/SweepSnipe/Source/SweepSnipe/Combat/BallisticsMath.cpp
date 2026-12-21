// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/BallisticsMath.h"

namespace SweepSnipe::Ballistics
{
	namespace
	{
		constexpr float SmallNumber = 1.e-6f;

		/** Samples across the sweep used to bracket the closest approach to a capsule. */
		constexpr int32 SweepBracketSamples = 32;
		constexpr int32 GoldenIterations = 40;
		constexpr int32 EdgeBisectIterations = 24;
		/** Rays tested for depth and occlusion across the part of the sweep that crosses a capsule. */
		constexpr int32 CrossingDepthSamples = 9;

		bool RaySphere(const FVector& Origin, const FVector& Direction, const FVector& Center, float Radius, float& OutT)
		{
			const FVector OC = Origin - Center;
			const float B = FVector::DotProduct(OC, Direction);
			const float C = OC.SizeSquared() - Radius * Radius;
			const float H = B * B - C;
			if (H < 0.f)
			{
				return false;
			}
			const float T = -B - FMath::Sqrt(H);
			if (T < 0.f)
			{
				return false;
			}
			OutT = T;
			return true;
		}

		FVector ClosestPointOnSegment(const FVector& P, const FVector& A, const FVector& B)
		{
			const FVector AB = B - A;
			const float LenSq = AB.SizeSquared();
			if (LenSq <= SmallNumber)
			{
				return A;
			}
			const float T = FMath::Clamp(FVector::DotProduct(P - A, AB) / LenSq, 0.f, 1.f);
			return A + AB * T;
		}
	}

	FVector FSweepSurface::OriginAt(float Alpha) const
	{
		return FMath::Lerp(Prev.Origin, Cur.Origin, Alpha);
	}

	FVector FSweepSurface::DirectionAt(float Alpha) const
	{
		if (Alpha <= 0.f)
		{
			return Prev.Direction;
		}
		if (Alpha >= 1.f)
		{
			return Cur.Direction;
		}
		const FQuat Between = FQuat::FindBetweenNormals(Prev.Direction, Cur.Direction);
		return FQuat::Slerp(FQuat::Identity, Between, Alpha).RotateVector(Prev.Direction).GetSafeNormal();
	}

	float FSweepSurface::SweepAngleDegrees() const
	{
		return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Prev.Direction, Cur.Direction), -1.f, 1.f)));
	}

	float SegmentSegmentDistanceSquared(const FVector& P0, const FVector& P1, const FVector& Q0, const FVector& Q1, float& OutS, float& OutT)
	{
		const FVector D1 = P1 - P0;
		const FVector D2 = Q1 - Q0;
		const FVector R = P0 - Q0;
		const float A = D1.SizeSquared();
		const float E = D2.SizeSquared();
		const float F = FVector::DotProduct(D2, R);

		float S = 0.f;
		float T = 0.f;
		if (A <= SmallNumber && E <= SmallNumber)
		{
			S = T = 0.f;
		}
		else if (A <= SmallNumber)
		{
			S = 0.f;
			T = FMath::Clamp(F / E, 0.f, 1.f);
		}
		else
		{
			const float C = FVector::DotProduct(D1, R);
			if (E <= SmallNumber)
			{
				T = 0.f;
				S = FMath::Clamp(-C / A, 0.f, 1.f);
			}
			else
			{
				const float B = FVector::DotProduct(D1, D2);
				const float Denom = A * E - B * B;
				S = Denom > SmallNumber ? FMath::Clamp((B * F - C * E) / Denom, 0.f, 1.f) : 0.f;
				T = (B * S + F) / E;
				if (T < 0.f)
				{
					T = 0.f;
					S = FMath::Clamp(-C / A, 0.f, 1.f);
				}
				else if (T > 1.f)
				{
					T = 1.f;
					S = FMath::Clamp((B - C) / A, 0.f, 1.f);
				}
			}
		}

		OutS = S;
		OutT = T;
		return FVector::DistSquared(P0 + D1 * S, Q0 + D2 * T);
	}

	bool RayCapsule(const FVector& Origin, const FVector& Direction, float MaxDistance, const FVector& A, const FVector& B, float Radius, float& OutDistance, FVector& OutNormal)
	{
		// Starting inside counts as an immediate hit.
		if (FVector::DistSquared(Origin, ClosestPointOnSegment(Origin, A, B)) <= Radius * Radius)
		{
			OutDistance = 0.f;
			OutNormal = -Direction;
			return true;
		}

		float BestT = TNumericLimits<float>::Max();

		// The capsule is the union of a finite cylinder and two end spheres; the first entry is the nearest entry of any part.
		const FVector BA = B - A;
		const float BABA = BA.SizeSquared();
		if (BABA > SmallNumber)
		{
			const FVector OA = Origin - A;
			const float BARD = FVector::DotProduct(BA, Direction);
			const float BAOA = FVector::DotProduct(BA, OA);
			const float RDOA = FVector::DotProduct(Direction, OA);
			const float OAOA = OA.SizeSquared();
			const float QA = BABA - BARD * BARD;
			const float QB = BABA * RDOA - BAOA * BARD;
			const float QC = BABA * OAOA - BAOA * BAOA - Radius * Radius * BABA;
			const float H = QB * QB - QA * QC;
			if (QA > SmallNumber && H >= 0.f)
			{
				const float T = (-QB - FMath::Sqrt(H)) / QA;
				const float Y = BAOA + T * BARD;
				if (T >= 0.f && Y > 0.f && Y < BABA)
				{
					BestT = T;
				}
			}
		}

		float SphereT = 0.f;
		if (RaySphere(Origin, Direction, A, Radius, SphereT))
		{
			BestT = FMath::Min(BestT, SphereT);
		}
		if (BABA > SmallNumber && RaySphere(Origin, Direction, B, Radius, SphereT))
		{
			BestT = FMath::Min(BestT, SphereT);
		}

		if (BestT > MaxDistance)
		{
			return false;
		}

		OutDistance = BestT;
		const FVector HitPoint = Origin + Direction * BestT;
		OutNormal = (HitPoint - ClosestPointOnSegment(HitPoint, A, B)).GetSafeNormal(SmallNumber, -Direction);
		return true;
	}

	TOptional<FSectionHit> SweepCapsule(const FSweepSurface& Surface, const FSectionCapsule& Capsule, FOcclusionFn IsOccluded)
	{
		const float Range = Surface.Range;
		if (Range <= 0.f)
		{
			return {};
		}

		// Clearance between the capsule and the ray at a point across the sweep; <= 0 means that ray reaches it.
		auto Clearance = [&Surface, &Capsule, Range](float Alpha)
		{
			const FVector O = Surface.OriginAt(Alpha);
			const FVector D = Surface.DirectionAt(Alpha);
			float S, T;
			return FMath::Sqrt(SegmentSegmentDistanceSquared(O, O + D * Range, Capsule.A, Capsule.B, S, T)) - Capsule.Radius;
		};

		// Bracket the closest approach, then refine it: the clearance is unimodal across a sweep of less than 180 degrees.
		int32 BestSample = 0;
		float BestClearance = TNumericLimits<float>::Max();
		for (int32 Index = 0; Index <= SweepBracketSamples; ++Index)
		{
			const float Value = Clearance(float(Index) / SweepBracketSamples);
			if (Value < BestClearance)
			{
				BestClearance = Value;
				BestSample = Index;
			}
		}

		float Lo = float(FMath::Max(BestSample - 1, 0)) / SweepBracketSamples;
		float Hi = float(FMath::Min(BestSample + 1, SweepBracketSamples)) / SweepBracketSamples;
		float BestAlpha = float(BestSample) / SweepBracketSamples;
		if (BestClearance > 0.f)
		{
			constexpr float InvPhi = 0.6180339887f;
			float X1 = Hi - InvPhi * (Hi - Lo);
			float X2 = Lo + InvPhi * (Hi - Lo);
			float F1 = Clearance(X1);
			float F2 = Clearance(X2);
			for (int32 Iter = 0; Iter < GoldenIterations && BestClearance > 0.f; ++Iter)
			{
				if (F1 < F2)
				{
					Hi = X2;
					X2 = X1;
					F2 = F1;
					X1 = Hi - InvPhi * (Hi - Lo);
					F1 = Clearance(X1);
				}
				else
				{
					Lo = X1;
					X1 = X2;
					F1 = F2;
					X2 = Lo + InvPhi * (Hi - Lo);
					F2 = Clearance(X2);
				}
				const float Candidate = F1 < F2 ? X1 : X2;
				const float CandidateValue = FMath::Min(F1, F2);
				if (CandidateValue < BestClearance)
				{
					BestClearance = CandidateValue;
					BestAlpha = Candidate;
				}
			}
		}

		if (BestClearance > 0.f)
		{
			return {};
		}

		// Find the part of the sweep whose rays reach the capsule.
		auto FindEdge = [&Clearance](float Inside, float Outside)
		{
			if (Clearance(Outside) <= 0.f)
			{
				return Outside;
			}
			for (int32 Iter = 0; Iter < EdgeBisectIterations; ++Iter)
			{
				const float Mid = 0.5f * (Inside + Outside);
				if (Clearance(Mid) <= 0.f)
				{
					Inside = Mid;
				}
				else
				{
					Outside = Mid;
				}
			}
			return Inside;
		};
		const float CrossLo = FindEdge(BestAlpha, 0.f);
		const float CrossHi = FindEdge(BestAlpha, 1.f);

		// The nearest visible point of the crossing wins.
		TOptional<FSectionHit> Best;
		auto TryAlpha = [&](float Alpha)
		{
			const FVector O = Surface.OriginAt(Alpha);
			const FVector D = Surface.DirectionAt(Alpha);
			float Distance;
			FVector Normal;
			if (!RayCapsule(O, D, Range, Capsule.A, Capsule.B, Capsule.Radius, Distance, Normal))
			{
				return;
			}
			if (Best.IsSet() && Distance >= Best->Distance)
			{
				return;
			}
			const FVector Location = O + D * Distance;
			if (IsOccluded(O, Location))
			{
				return;
			}
			FSectionHit Hit;
			Hit.TargetIndex = Capsule.TargetIndex;
			Hit.Type = Capsule.Type;
			Hit.Distance = Distance;
			Hit.SweepAlpha = Alpha;
			Hit.Location = Location;
			Hit.Normal = Normal;
			Best = Hit;
		};

		TryAlpha(BestAlpha);
		for (int32 Index = 0; Index < CrossingDepthSamples; ++Index)
		{
			const float T = CrossingDepthSamples > 1 ? float(Index) / (CrossingDepthSamples - 1) : 0.5f;
			TryAlpha(FMath::Lerp(CrossLo, CrossHi, T));
		}
		return Best;
	}

	namespace
	{
		/** Keep the nearest hit per target and sort by distance. */
		TArray<FSectionHit> NearestPerTarget(TArray<FSectionHit>&& Hits)
		{
			Hits.Sort([](const FSectionHit& L, const FSectionHit& R) { return L.Distance < R.Distance; });
			TArray<FSectionHit> Result;
			TSet<int32> SeenTargets;
			for (const FSectionHit& Hit : Hits)
			{
				bool bAlreadySeen = false;
				SeenTargets.Add(Hit.TargetIndex, &bAlreadySeen);
				if (!bAlreadySeen)
				{
					Result.Add(Hit);
				}
			}
			return Result;
		}
	}

	TArray<FSectionHit> ResolveSweep(const FSweepSurface& Surface, TConstArrayView<FSectionCapsule> Capsules, float MaxDistance, FOcclusionFn IsOccluded)
	{
		TArray<FSectionHit> Hits;
		for (int32 Index = 0; Index < Capsules.Num(); ++Index)
		{
			if (TOptional<FSectionHit> Hit = SweepCapsule(Surface, Capsules[Index], IsOccluded))
			{
				if (Hit->Distance < MaxDistance)
				{
					Hit->CapsuleIndex = Index;
					Hits.Add(*Hit);
				}
			}
		}
		return NearestPerTarget(MoveTemp(Hits));
	}

	TArray<FSectionHit> ResolveRay(const FVector& Origin, const FVector& Direction, float Length, TConstArrayView<FSectionCapsule> Capsules)
	{
		TArray<FSectionHit> Hits;
		for (int32 Index = 0; Index < Capsules.Num(); ++Index)
		{
			const FSectionCapsule& Capsule = Capsules[Index];
			float Distance;
			FVector Normal;
			if (RayCapsule(Origin, Direction, Length, Capsule.A, Capsule.B, Capsule.Radius, Distance, Normal))
			{
				FSectionHit Hit;
				Hit.CapsuleIndex = Index;
				Hit.TargetIndex = Capsule.TargetIndex;
				Hit.Type = Capsule.Type;
				Hit.Distance = Distance;
				Hit.Location = Origin + Direction * Distance;
				Hit.Normal = Normal;
				Hits.Add(Hit);
			}
		}
		return NearestPerTarget(MoveTemp(Hits));
	}

	float ImpactAngleDegrees(const FVector& Direction, const FVector& SurfaceNormal)
	{
		return FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FMath::Abs(FVector::DotProduct(Direction, SurfaceNormal)), 0.f, 1.f)));
	}

	bool ShouldRicochet(const FVector& Direction, const FVector& SurfaceNormal, float MaxAngleDegrees, int32 BouncesSoFar, int32 MaxBounces)
	{
		return BouncesSoFar < MaxBounces && ImpactAngleDegrees(Direction, SurfaceNormal) <= MaxAngleDegrees;
	}

	FVector Reflect(const FVector& Direction, const FVector& SurfaceNormal)
	{
		return (Direction - 2.f * FVector::DotProduct(Direction, SurfaceNormal) * SurfaceNormal).GetSafeNormal();
	}

	bool PassesThrough(float ShieldAtImpact, int32 PenetrationsSoFar, int32 MaxPenetrations)
	{
		return ShieldAtImpact <= 0.f && (MaxPenetrations <= 0 || PenetrationsSoFar < MaxPenetrations);
	}

	FQuat SpreadRotation(const FVector& Aim, float MaxAngleDegrees, FRandomStream& Stream)
	{
		if (MaxAngleDegrees <= 0.f)
		{
			return FQuat::Identity;
		}
		// Uniform over the cone's cross-section: radius ~ sqrt(u).
		const float Angle = FMath::DegreesToRadians(MaxAngleDegrees) * FMath::Sqrt(Stream.FRand());
		const float Roll = UE_TWO_PI * Stream.FRand();
		FVector Y, Z;
		Aim.FindBestAxisVectors(Y, Z);
		const FVector Axis = (Y * FMath::Cos(Roll) + Z * FMath::Sin(Roll)).GetSafeNormal();
		return FQuat(Axis, Angle);
	}

	FVector ApplySpread(const FVector& Direction, float MaxAngleDegrees, FRandomStream& Stream)
	{
		return SpreadRotation(Direction, MaxAngleDegrees, Stream).RotateVector(Direction);
	}
}

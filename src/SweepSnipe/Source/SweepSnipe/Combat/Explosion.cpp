// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/Explosion.h"
#include "Combat/DamageSectionsComponent.h"
#include "Combat/SweepSnipeSimSubsystem.h"
#include "Combat/VitalsComponent.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"

namespace SweepSnipe::Explosions
{
	using namespace Ballistics;

	bool SweepBall(const UWorld& World, const FVector& From, const FVector& To, float Radius, FWorldHit& OutHit)
	{
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(SweepSnipeBall), /*bTraceComplex*/ true);
		FCollisionObjectQueryParams Objects;
		Objects.AddObjectTypesToQuery(ECC_WorldStatic);
		Objects.AddObjectTypesToQuery(ECC_WorldDynamic);

		FHitResult Hit;
		if (!World.SweepSingleByObjectType(Hit, From, To, FQuat::Identity, Objects, FCollisionShape::MakeSphere(Radius), Params))
		{
			return false;
		}
		OutHit.Distance = Hit.Distance;
		OutHit.Location = Hit.Location;
		OutHit.Normal = Hit.ImpactNormal;
		if (Hit.bStartPenetrating)
		{
			OutHit.Distance = 0.f;
			OutHit.Location = From + Hit.Normal * Hit.PenetrationDepth;
			OutHit.Normal = Hit.Normal;
		}
		return true;
	}

	bool IsExposed(const UWorld& World, const FVector& From, const FVector& Point)
	{
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(SweepSnipeBlast), /*bTraceComplex*/ true);
		FCollisionObjectQueryParams Objects;
		Objects.AddObjectTypesToQuery(ECC_WorldStatic);
		Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
		return !World.LineTraceTestByObjectType(From, Point, Objects, Params);
	}

	FResult Damage(UWorld& World, const FVector& Center, float Radius, TFunctionRef<Grenades::FBlast(float Distance)> BlastAt,
		AController* Cause, EWeaponKind Weapon, const UDamageSectionsComponent* StuckTo)
	{
		struct FVictim
		{
			TWeakObjectPtr<UVitalsComponent> Vitals;
			Grenades::FBlast Blast;
			FVector Location = FVector::ZeroVector;
			bool bCause = false;
			bool bStuck = false;
		};

		const USweepSnipeSimSubsystem* Sim = World.GetSubsystem<USweepSnipeSimSubsystem>();
		const APawn* CausePawn = Cause ? Cause->GetPawn() : nullptr;

		TArray<FSectionCapsule> Capsules;
		Sim->GatherCapsules(-1.0, nullptr, Capsules);
		// Cover protects: a target only counts through the sections the explosion can see.
		TMap<int32, float> NearestByTarget;
		for (const FSectionCapsule& Capsule : Capsules)
		{
			const float Distance = Grenades::DistanceToCapsule(Center, Capsule);
			const float* Nearest = NearestByTarget.Find(Capsule.TargetIndex);
			if (Distance < Radius && (!Nearest || Distance < *Nearest) && IsExposed(World, Center, 0.5 * (Capsule.A + Capsule.B)))
			{
				NearestByTarget.Add(Capsule.TargetIndex, Distance);
			}
		}
		if (StuckTo && StuckTo->IsHittable())
		{
			NearestByTarget.Add(StuckTo->GetTargetIndex(), 0.f);
		}

		TArray<FVictim> Victims;
		for (const TPair<int32, float>& Pair : NearestByTarget)
		{
			const UDamageSectionsComponent* Sections = Sim->GetTarget(Pair.Key);
			UVitalsComponent* Vitals = Sections ? Sections->GetOwner()->FindComponentByClass<UVitalsComponent>() : nullptr;
			if (!Vitals)
			{
				continue;
			}
			FVictim& Victim = Victims.AddDefaulted_GetRef();
			Victim.Vitals = Vitals;
			Victim.Blast = BlastAt(Pair.Value);
			Victim.Blast.bLethal |= Sections == StuckTo;
			Victim.Location = Sections->GetOwner()->GetActorLocation();
			Victim.bCause = Sections->GetOwner() == CausePawn;
			Victim.bStuck = Sections == StuckTo;
		}
		// A match can end on the first death, so someone who takes their opponent with them still scores.
		Victims.StableSort([](const FVictim& A, const FVictim& B) { return !A.bCause && B.bCause; });

		FResult Result;
		for (const FVictim& Victim : Victims)
		{
			UVitalsComponent* Vitals = Victim.Vitals.Get();
			if (!Vitals || Vitals->IsDead())
			{
				continue;
			}
			const FVector Direction = (Victim.Location - Center).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			const FHitOutcome Outcome = Vitals->ApplyBlast(Victim.Blast.Damage, Victim.Blast.bLethal, Cause, Center, Direction, Weapon, Victim.bStuck);
			if (!Victim.bCause)
			{
				Result.bHitOther = true;
				Result.bKilledOther |= Outcome.bKilled;
			}
		}
		return Result;
	}
}

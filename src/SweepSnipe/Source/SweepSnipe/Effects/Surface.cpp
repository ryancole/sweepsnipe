// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/Surface.h"
#include "Engine/World.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Settings/SweepSnipeSettings.h"

ESurface SweepSnipe::FindSurface(const UWorld& World, const FVector& Location, const FVector& Normal, double ReachCm)
{
	// From just outside to just inside. What comes over the network is rounded, and a cable car moves on a little meanwhile.
	const FVector Reach = Normal.GetSafeNormal() * ReachCm;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SweepSnipeSurface), /*bTraceComplex*/ true);
	Params.bReturnPhysicalMaterial = true;
	FCollisionObjectQueryParams Objects(ECC_WorldStatic); // As shots do.
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	FHitResult Hit;
	if (Reach.IsNearlyZero() || !World.LineTraceSingleByObjectType(Hit, Location + Reach, Location - Reach, Objects, Params))
	{
		return ESurface::Stone;
	}
	switch (const ESurface Surface = ESurface(UPhysicalMaterial::DetermineSurfaceType(Hit.PhysMaterial.Get())))
	{
	case ESurface::Metal:
	case ESurface::Wood:
	case ESurface::Earth:
		return Surface;
	default:
		return ESurface::Stone;
	}
}

const FSurfaceImpact& SweepSnipe::GetBulletImpact(ESurface Surface)
{
	static const FSurfaceImpact Nothing;
	const TMap<ESurface, FSurfaceImpact>& Impacts = USweepSnipeSettings::Get().BulletImpacts;
	const FSurfaceImpact* Found = Impacts.Find(Surface);
	Found = Found ? Found : Impacts.Find(ESurface::Stone);
	return Found ? *Found : Nothing;
}

TConstArrayView<FSoftObjectPath> SweepSnipe::GetFootsteps(ESurface Surface)
{
	const TMap<ESurface, FSurfaceFootsteps>& Footsteps = USweepSnipeSettings::Get().Footsteps;
	const FSurfaceFootsteps* Found = Footsteps.Find(Surface);
	Found = Found ? Found : Footsteps.Find(ESurface::Stone);
	return Found ? TConstArrayView<FSoftObjectPath>(Found->Sounds) : TConstArrayView<FSoftObjectPath>();
}

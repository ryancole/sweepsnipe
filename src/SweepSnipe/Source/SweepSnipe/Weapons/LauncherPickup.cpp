// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapons/LauncherPickup.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Player/SweepSnipeCharacter.h"
#include "Settings/SweepSnipeSettings.h"
#include "Weapons/RocketLauncherComponent.h"

namespace
{
	/** Warm, unlike a grenade's blue. */
	const FLinearColor GlowColor(1.f, 0.45f, 0.1f);
	constexpr float GlowIntensity = 2500.f;
	constexpr float GlowRadiusCm = 300.f;

	/** From the mesh's origin, its grip, to the side it lies on. */
	constexpr double LyingHeightCm = 16.0;
	/** Dropped over a pit deeper than this, it's lost. */
	constexpr double DropDepthCm = 5000.0;
}

ALauncherPickup::ALauncherPickup()
{
	Glow->SetIntensity(GlowIntensity);
	Glow->SetAttenuationRadius(GlowRadiusCm);
	Glow->SetLightColor(GlowColor);
	Glow->SetRelativeLocation(FVector(0.0, 40.0, 0.0)); // Lying on its left side, its right is up.
}

ALauncherPickup* ALauncherPickup::Drop(UWorld& World, const FVector& Location, float Yaw, int32 InRockets)
{
	const float Seconds = USweepSnipeSettings::Get().LauncherDroppedSeconds;
	FHitResult Ground;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(SweepSnipeLauncherDrop), /*bTraceComplex*/ true);
	if (InRockets <= 0 || Seconds <= 0.f
		|| !World.LineTraceSingleByObjectType(Ground, Location, Location - FVector(0.0, 0.0, DropDepthCm), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		return nullptr;
	}
	const FTransform Transform(FRotator(0.f, Yaw, -90.f), Ground.ImpactPoint + FVector(0.0, 0.0, LyingHeightCm));
	ALauncherPickup* Pickup = World.SpawnActorDeferred<ALauncherPickup>(StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Pickup)
	{
		Pickup->DroppedRockets = InRockets;
		Pickup->FinishSpawning(Transform);
		Pickup->SetLifeSpan(Seconds);
	}
	return Pickup;
}

FSoftObjectPath ALauncherPickup::GetMeshAsset() const
{
	return USweepSnipeSettings::Get().LauncherMesh;
}

float ALauncherPickup::GetDefaultRespawnSeconds() const
{
	return USweepSnipeSettings::Get().LauncherRespawnSeconds;
}

bool ALauncherPickup::CanTake(const ASweepSnipeCharacter& Player) const
{
	return Player.GetLauncher()->HasRoom();
}

void ALauncherPickup::Take(ASweepSnipeCharacter& Player)
{
	Player.GetLauncher()->PickUp(DroppedRockets > 0 ? DroppedRockets : USweepSnipeSettings::Get().LauncherPickupRockets);
}

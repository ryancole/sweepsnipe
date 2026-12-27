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

	/** How fast it turns as it falls from someone's hands. */
	const FVector DropSpinDegrees(0.0, 0.0, 60.0);
}

ALauncherPickup::ALauncherPickup()
{
	Glow->SetIntensity(GlowIntensity);
	Glow->SetAttenuationRadius(GlowRadiusCm);
	Glow->SetLightColor(GlowColor);
	GlowLiftCm = 40.f;
}

ALauncherPickup* ALauncherPickup::Drop(UWorld& World, const FVector& Location, float Yaw, const FVector& Velocity, int32 InRockets)
{
	const float Seconds = USweepSnipeSettings::Get().LauncherDroppedSeconds;
	if (InRockets <= 0 || Seconds <= 0.f)
	{
		return nullptr;
	}
	const FTransform Transform(FRotator(0.f, Yaw, -90.f), Location);
	ALauncherPickup* Pickup = World.SpawnActorDeferred<ALauncherPickup>(StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Pickup)
	{
		Pickup->DroppedRockets = InRockets;
		Pickup->FinishSpawning(Transform);
		Pickup->SetLifeSpan(Seconds);
		Pickup->Mesh->SetPhysicsLinearVelocity(Velocity);
		Pickup->Mesh->SetPhysicsAngularVelocityInDegrees(DropSpinDegrees);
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

float ALauncherPickup::GetMassKg() const
{
	return USweepSnipeSettings::Get().LauncherMassKg;
}

bool ALauncherPickup::CanTake(const ASweepSnipeCharacter& Player) const
{
	return Player.GetLauncher()->HasRoom();
}

void ALauncherPickup::Take(ASweepSnipeCharacter& Player)
{
	Player.GetLauncher()->PickUp(DroppedRockets > 0 ? DroppedRockets : USweepSnipeSettings::Get().LauncherPickupRockets);
}

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapons/GrenadePickup.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/SweepSnipeCharacter.h"
#include "Settings/SweepSnipeSettings.h"
#include "Weapons/GrenadeComponent.h"

namespace
{
	/** Drawn bigger than a thrown one, to be seen from a distance. */
	constexpr float DrawnScale = 1.5f;

	/** Steady and dimmer than a thrown one, which pulses and smokes. */
	constexpr float CoreBrightness = 2.5f;
	constexpr float GlowIntensity = 1200.f;
	constexpr float GlowRadiusCm = 200.f;
}

AGrenadePickup::AGrenadePickup()
{
	Mesh->SetRelativeScale3D(FVector(DrawnScale));
	Glow->SetIntensity(GlowIntensity);
	Glow->SetAttenuationRadius(GlowRadiusCm);
}

void AGrenadePickup::BeginPlay()
{
	Super::BeginPlay();
	const FLinearColor Color = USweepSnipeSettings::Get().GrenadeColor;
	Glow->SetLightColor(Color);
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (UMaterialInstanceDynamic* Material = Mesh->CreateDynamicMaterialInstance(Mesh->GetMaterialIndex(TEXT("Core"))))
		{
			Material->SetVectorParameterValue(TEXT("Color"), Color);
			Material->SetScalarParameterValue(TEXT("Brightness"), CoreBrightness);
		}
	}
}

FSoftObjectPath AGrenadePickup::GetMeshAsset() const
{
	return USweepSnipeSettings::Get().GrenadeMesh;
}

float AGrenadePickup::GetDefaultRespawnSeconds() const
{
	return USweepSnipeSettings::Get().GrenadePickupRespawnSeconds;
}

float AGrenadePickup::GetMassKg() const
{
	return USweepSnipeSettings::Get().GrenadeMassKg;
}

bool AGrenadePickup::CanTake(const ASweepSnipeCharacter& Player) const
{
	return Player.GetGrenades()->HasRoom();
}

void AGrenadePickup::Take(ASweepSnipeCharacter& Player)
{
	Player.GetGrenades()->PickUp();
}

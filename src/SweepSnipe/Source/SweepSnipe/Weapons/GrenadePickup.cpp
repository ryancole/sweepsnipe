// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapons/GrenadePickup.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Player/SweepSnipeCharacter.h"
#include "Settings/SweepSnipeSettings.h"
#include "Weapons/GrenadeComponent.h"

namespace
{
	/** Drawn bigger than a thrown one, to be seen from a distance. */
	constexpr float DrawnScale = 1.5f;

	/** How far above or below a player's body it can be and still be taken. */
	constexpr float VerticalReachCm = 30.f;

	/** Steady and dimmer than a thrown one, which pulses and smokes. */
	constexpr float CoreBrightness = 2.5f;
	constexpr float GlowIntensity = 1200.f;
	constexpr float GlowRadiusCm = 200.f;
}

AGrenadePickup::AGrenadePickup()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f;
	bReplicates = true;
	bAlwaysRelevant = true;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetRelativeScale3D(FVector(DrawnScale));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->bReceivesDecals = false;
	SetRootComponent(Mesh);

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Mesh);
	Glow->SetCastShadows(false);
	Glow->SetIntensity(GlowIntensity);
	Glow->SetAttenuationRadius(GlowRadiusCm);
}

void AGrenadePickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGrenadePickup, bAvailable);
}

void AGrenadePickup::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Mesh->SetStaticMesh(Cast<UStaticMesh>(USweepSnipeSettings::Get().GrenadeMesh.TryLoad()));
}

void AGrenadePickup::RestoreAll(UWorld& World)
{
	for (TActorIterator<AGrenadePickup> It(&World); It; ++It)
	{
		It->SetAvailable(true);
	}
}

void AGrenadePickup::BeginPlay()
{
	Super::BeginPlay();
	SetActorTickEnabled(HasAuthority());

	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	Mesh->SetStaticMesh(Cast<UStaticMesh>(Settings.GrenadeMesh.TryLoad())); // Construction only runs in the editor for placed ones.
	const FLinearColor Color = Settings.GrenadeColor;
	Glow->SetLightColor(Color);
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (UMaterialInstanceDynamic* Material = Mesh->CreateDynamicMaterialInstance(Mesh->GetMaterialIndex(TEXT("Core"))))
		{
			Material->SetVectorParameterValue(TEXT("Color"), Color);
			Material->SetScalarParameterValue(TEXT("Brightness"), CoreBrightness);
		}
	}
	OnRep_Available();
}

bool AGrenadePickup::IsInReach(const ASweepSnipeCharacter& Player) const
{
	const FVector Offset = GetActorLocation() - Player.GetActorLocation();
	float Radius = 0.f;
	float HalfHeight = 0.f;
	Player.GetSimpleCollisionCylinder(Radius, HalfHeight);
	return Offset.SizeSquared2D() <= FMath::Square(USweepSnipeSettings::Get().GrenadePickupReachCm) && FMath::Abs(Offset.Z) <= HalfHeight + VerticalReachCm;
}

void AGrenadePickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const double Now = GetWorld()->GetTimeSeconds();
	if (!bAvailable)
	{
		if (Now >= RestoreTime)
		{
			SetAvailable(true);
		}
		return;
	}

	// Checked continuously, not on touching it: someone standing here with full pockets gets it after throwing one.
	// If two players reach it together, the closer one does.
	UGrenadeComponent* Taker = nullptr;
	double NearestSquared = TNumericLimits<double>::Max();
	for (TActorIterator<ASweepSnipeCharacter> It(GetWorld()); It; ++It)
	{
		const double DistanceSquared = FVector::DistSquared2D(It->GetActorLocation(), GetActorLocation());
		if (DistanceSquared < NearestSquared && It->GetGrenades()->HasRoom() && IsInReach(**It))
		{
			NearestSquared = DistanceSquared;
			Taker = It->GetGrenades();
		}
	}
	if (Taker)
	{
		Taker->PickUp();
		RestoreTime = Now + (RespawnSeconds >= 0.f ? RespawnSeconds : USweepSnipeSettings::Get().GrenadePickupRespawnSeconds);
		SetAvailable(false);
	}
}

void AGrenadePickup::SetAvailable(bool bInAvailable)
{
	if (bAvailable != bInAvailable)
	{
		bAvailable = bInAvailable;
		ForceNetUpdate();
		OnRep_Available();
	}
}

void AGrenadePickup::OnRep_Available()
{
	SetActorHiddenInGame(!bAvailable);
	Glow->SetVisibility(bAvailable);
}

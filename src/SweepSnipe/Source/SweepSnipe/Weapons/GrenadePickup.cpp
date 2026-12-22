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
#include "UObject/ConstructorHelpers.h"
#include "Weapons/GrenadeComponent.h"

namespace
{
	/** Drawn bigger than a thrown one, to be seen from a distance (engine shapes are 100 cm across). */
	constexpr float DrawnDiameterCm = 18.f;

	/** How far above or below a player's body it can be and still be taken. */
	constexpr float VerticalReachCm = 30.f;

	/** Steady and dimmer than a thrown one, whose glow pulses. */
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

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> GlowMaterial(TEXT("/Game/SweepSnipe/Effects/M_GrenadeGlow.M_GrenadeGlow"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShapeMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	Core = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Core"));
	Core->SetStaticMesh(Sphere.Object);
	Core->SetMaterial(0, GlowMaterial.Object);
	Core->SetRelativeScale3D(FVector(DrawnDiameterCm / 100.f));
	Core->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Core->SetGenerateOverlapEvents(false);
	Core->SetCastShadow(false);
	SetRootComponent(Core);

	Band = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Band"));
	Band->SetupAttachment(Core);
	Band->SetStaticMesh(Cylinder.Object);
	Band->SetMaterial(0, ShapeMaterial.Object);
	Band->SetRelativeScale3D(FVector(1.12f, 1.12f, 0.25f));
	Band->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Band->SetGenerateOverlapEvents(false);

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Core);
	Glow->SetCastShadows(false);
	Glow->SetIntensity(GlowIntensity);
	Glow->SetAttenuationRadius(GlowRadiusCm);
}

void AGrenadePickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGrenadePickup, bAvailable);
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

	const FLinearColor Color = USweepSnipeSettings::Get().GrenadeColor;
	Glow->SetLightColor(Color);
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (UMaterialInstanceDynamic* Material = Core->CreateDynamicMaterialInstance(0))
		{
			Material->SetVectorParameterValue(TEXT("Color"), Color);
			Material->SetScalarParameterValue(TEXT("Brightness"), CoreBrightness);
		}
		if (UMaterialInstanceDynamic* Material = Band->CreateDynamicMaterialInstance(0))
		{
			Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.03f, 0.03f, 0.035f));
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

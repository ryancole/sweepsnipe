// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapons/ItemPickup.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Player/SweepSnipeCharacter.h"
#include "Settings/SweepSnipeSettings.h"

namespace
{
	/** How far above or below a player's body it can be and still be taken. */
	constexpr float VerticalReachCm = 30.f;
}

AItemPickup::AItemPickup()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f;
	bReplicates = true;
	bAlwaysRelevant = true;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->bReceivesDecals = false;
	SetRootComponent(Mesh);

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Mesh);
	Glow->SetCastShadows(false);
}

void AItemPickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AItemPickup, bAvailable);
}

void AItemPickup::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Mesh->SetStaticMesh(Cast<UStaticMesh>(GetMeshAsset().TryLoad()));
}

void AItemPickup::RestoreAll(UWorld& World)
{
	for (TActorIterator<AItemPickup> It(&World); It; ++It)
	{
		if (It->IsDropped())
		{
			It->Destroy();
		}
		else
		{
			It->SetAvailable(true);
		}
	}
}

void AItemPickup::BeginPlay()
{
	Super::BeginPlay();
	SetActorTickEnabled(HasAuthority());
	Mesh->SetStaticMesh(Cast<UStaticMesh>(GetMeshAsset().TryLoad())); // Construction only runs in the editor for placed ones.
	OnRep_Available();
}

bool AItemPickup::IsInReach(const ASweepSnipeCharacter& Player) const
{
	const FVector Offset = GetActorLocation() - Player.GetActorLocation();
	float Radius = 0.f;
	float HalfHeight = 0.f;
	Player.GetSimpleCollisionCylinder(Radius, HalfHeight);
	return Offset.SizeSquared2D() <= FMath::Square(USweepSnipeSettings::Get().GrenadePickupReachCm) && FMath::Abs(Offset.Z) <= HalfHeight + VerticalReachCm;
}

void AItemPickup::Tick(float DeltaSeconds)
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

	// Checked continuously, not on touching it: someone standing here with full pockets gets it after using some.
	// If two players reach it together, the closer one does.
	ASweepSnipeCharacter* Taker = nullptr;
	double NearestSquared = TNumericLimits<double>::Max();
	for (TActorIterator<ASweepSnipeCharacter> It(GetWorld()); It; ++It)
	{
		const double DistanceSquared = FVector::DistSquared2D(It->GetActorLocation(), GetActorLocation());
		if (DistanceSquared < NearestSquared && CanTake(**It) && IsInReach(**It))
		{
			NearestSquared = DistanceSquared;
			Taker = *It;
		}
	}
	if (Taker)
	{
		Take(*Taker);
		if (IsDropped())
		{
			Destroy();
			return;
		}
		RestoreTime = Now + (RespawnSeconds >= 0.f ? RespawnSeconds : GetDefaultRespawnSeconds());
		SetAvailable(false);
	}
}

void AItemPickup::SetAvailable(bool bInAvailable)
{
	if (bAvailable != bInAvailable)
	{
		bAvailable = bInAvailable;
		ForceNetUpdate();
		OnRep_Available();
	}
}

void AItemPickup::OnRep_Available()
{
	SetActorHiddenInGame(!bAvailable);
	Glow->SetVisibility(bAvailable);
}

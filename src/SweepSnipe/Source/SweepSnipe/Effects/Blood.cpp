// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/Blood.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Settings/SweepSnipeSettings.h"

namespace
{
	const TCHAR* DropMeshPath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	constexpr float DropMeshSizeCm = 100.f;

	/** Drops still in the air after this long vanish. */
	constexpr float SpraySeconds = 2.f;

	constexpr float MinDropSizeCm = 0.8f;
	constexpr float MaxDropSizeCm = 3.f;

	/** A drop is drawn twice as long at this speed (cm/s), and so on up to the most it stretches. */
	constexpr float StretchSpeed = 250.f;
	constexpr float MaxStretch = 5.f;

	/** One drop in this many leaves a stain. */
	constexpr int32 DropsPerStain = 3;

	// Drops that carry on with the hit, and the slower, wider share that sprays back from it.
	constexpr float BackShare = 0.3f;
	constexpr float ForwardConeDegrees = 22.f;
	constexpr float BackConeDegrees = 40.f;
	constexpr float ForwardMinSpeed = 200.f;
	constexpr float ForwardMaxSpeed = 850.f;
	constexpr float BackMinSpeed = 80.f;
	constexpr float BackMaxSpeed = 320.f;
	constexpr float LiftSpeed = 90.f;

	constexpr float MistSeconds = 0.5f;
	constexpr float MistStartRadiusCm = 10.f;
	constexpr float MistEndRadiusCm = 45.f;
	constexpr float MistOpacity = 0.95f;

	/** How far back from the hit the mist hangs, so the body doesn't hide it. */
	constexpr float MistBackCm = 14.f;

	/** Stains vary in size by this much either way. */
	constexpr float StainSizeVariation = 0.5f;
}

void ABloodStain::Place(UWorld* World, const FVector& Location, const FVector& Normal)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const float Size = Settings.BloodStainSizeCm * FMath::FRandRange(1.f - StainSizeVariation, 1.f + StainSizeVariation);
	if (ABloodStain* Stain = Cast<ABloodStain>(PlaceMark(World, StaticClass(), Location, Normal, Settings.BloodStainMaterial, Size, Settings.MaxBloodStains)))
	{
		// Each has its own outline.
		if (UMaterialInstanceDynamic* Material = Stain->Decal->CreateDynamicMaterialInstance())
		{
			Material->SetScalarParameterValue(TEXT("Seed"), FMath::FRandRange(0.f, 100.f));
		}
	}
}

ABloodSpray::ABloodSpray()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	DropMesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Drops"));
	DropMesh->SetupAttachment(RootComponent);
	DropMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DropMesh->SetGenerateOverlapEvents(false);
	DropMesh->SetCanEverAffectNavigation(false);
	DropMesh->SetCastShadow(false);
	DropMesh->bReceivesDecals = false;

	Mist = CreateDefaultSubobject<UMaterialBillboardComponent>(TEXT("Mist"));
	Mist->SetupAttachment(RootComponent);
	Mist->SetCastShadow(false);
}

void ABloodSpray::Burst(UWorld* World, const FVector& Location, const FVector& Direction)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	if (!World || World->GetNetMode() == NM_DedicatedServer || Settings.BloodDrops <= 0)
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	ABloodSpray* Spray = World->SpawnActor<ABloodSpray>(StaticClass(), FTransform(Location), Params);
	if (!Spray)
	{
		return;
	}

	const FVector Forward = Direction.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	const int32 BackDrops = FMath::RoundToInt32(Settings.BloodDrops * BackShare);
	TArray<FTransform> Transforms;
	for (int32 Index = 0; Index < Settings.BloodDrops; ++Index)
	{
		const bool bBack = Index < BackDrops;
		FDrop& Drop = Spray->Drops.AddDefaulted_GetRef();
		Drop.Position = Location;
		Drop.Velocity = FMath::VRandCone(bBack ? -Forward : Forward, FMath::DegreesToRadians(bBack ? BackConeDegrees : ForwardConeDegrees))
			* (bBack ? FMath::FRandRange(BackMinSpeed, BackMaxSpeed) : FMath::FRandRange(ForwardMinSpeed, ForwardMaxSpeed));
		Drop.Velocity.Z += LiftSpeed;
		Drop.Size = FMath::FRandRange(MinDropSizeCm, MaxDropSizeCm);
		Drop.bStains = Index % DropsPerStain == 0;
		Transforms.Emplace(FQuat::Identity, Location, FVector(Drop.Size / DropMeshSizeCm));
	}
	Spray->DropMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, DropMeshPath));
	Spray->DropMesh->SetMaterial(0, Cast<UMaterialInterface>(Settings.BloodDropMaterial.TryLoad()));
	Spray->DropMesh->AddInstances(Transforms, false, true);

	if (UMaterialInterface* Material = Cast<UMaterialInterface>(Settings.BloodMistMaterial.TryLoad()))
	{
		Spray->MistMaterial = UMaterialInstanceDynamic::Create(Material, Spray);
		Spray->MistMaterial->SetScalarParameterValue(TEXT("Seed"), FMath::FRandRange(0.f, 100.f));
		Spray->Mist->SetWorldLocation(Location - Forward * MistBackCm);
		// As big as it gets: the material draws it smaller until then.
		Spray->Mist->AddElement(Spray->MistMaterial, nullptr, false, MistEndRadiusCm, MistEndRadiusCm, nullptr);
		Spray->DrawMist();
	}
}

void ABloodSpray::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	MoveDrops(DeltaSeconds);
	DrawMist();

	const bool bFlying = Drops.ContainsByPredicate([](const FDrop& Drop) { return !Drop.bLanded; });
	if (Age >= SpraySeconds || (!bFlying && Age >= MistSeconds))
	{
		Destroy();
	}
}

void ABloodSpray::MoveDrops(float DeltaSeconds)
{
	FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(SweepSnipeBlood), /*bTraceComplex*/ false);
	const FVector Fall(0.0, 0.0, GetWorld()->GetGravityZ() * DeltaSeconds);

	TArray<FTransform> Transforms;
	Transforms.Reserve(Drops.Num());
	for (FDrop& Drop : Drops)
	{
		if (!Drop.bLanded)
		{
			const FVector Next = Drop.Position + (Drop.Velocity + 0.5 * Fall) * DeltaSeconds;
			FHitResult Hit;
			if (GetWorld()->LineTraceSingleByObjectType(Hit, Drop.Position, Next, Objects, Params))
			{
				Drop.bLanded = true;
				if (Drop.bStains && !Hit.bStartPenetrating)
				{
					ABloodStain::Place(GetWorld(), Hit.ImpactPoint, Hit.ImpactNormal);
				}
			}
			Drop.Position = Next;
			Drop.Velocity += Fall;
		}
		const double Width = Drop.bLanded ? 0.0 : Drop.Size / DropMeshSizeCm;
		const double Stretch = FMath::Min(1.0 + Drop.Velocity.Size() / StretchSpeed, double(MaxStretch));
		Transforms.Emplace(Drop.Velocity.ToOrientationQuat(), Drop.Position, FVector(Width * Stretch, Width, Width));
	}
	DropMesh->BatchUpdateInstancesTransforms(0, Transforms, /*bWorldSpace*/ true, /*bMarkRenderStateDirty*/ true, /*bTeleport*/ true);
}

void ABloodSpray::DrawMist()
{
	if (!MistMaterial)
	{
		return;
	}
	const float Progress = FMath::Min(Age / MistSeconds, 1.f);
	// Bursts out fast, then hangs.
	const float Radius = FMath::Lerp(MistStartRadiusCm, MistEndRadiusCm, FMath::InterpEaseOut(0.f, 1.f, Progress, 3.f));
	MistMaterial->SetScalarParameterValue(TEXT("Opacity"), MistOpacity * (1.f - Progress));
	MistMaterial->SetScalarParameterValue(TEXT("Size"), Radius / MistEndRadiusCm);
}

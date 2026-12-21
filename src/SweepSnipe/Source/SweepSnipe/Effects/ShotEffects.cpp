// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/ShotEffects.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	const TCHAR* CylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* SpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* ShapeMaterialPath = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");

	template <typename T>
	T* LoadCached(const TCHAR* Path)
	{
		static TMap<FString, TWeakObjectPtr<UObject>> Cache;
		TWeakObjectPtr<UObject>& Entry = Cache.FindOrAdd(Path);
		if (!Entry.IsValid())
		{
			Entry = LoadObject<T>(nullptr, Path);
		}
		return Cast<T>(Entry.Get());
	}

	bool ShouldSpawn(const UWorld* World)
	{
		return World && World->GetNetMode() != NM_DedicatedServer;
	}

	AShotEffectActor* SpawnEffect(UWorld* World, const FTransform& Transform)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		return World->SpawnActor<AShotEffectActor>(AShotEffectActor::StaticClass(), Transform, Params);
	}

	/** Engine basic shapes are 100 cm across. */
	constexpr float ShapeSize = 100.f;
}

AShotEffectActor::AShotEffectActor()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);

	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComponent->SetCastShadow(false);
	MeshComponent->SetGenerateOverlapEvents(false);
	RootComponent = MeshComponent;

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(MeshComponent);
	Light->SetCastShadows(false);
	Light->SetIntensity(0.f);
	Light->SetVisibility(false);
}

void AShotEffectActor::Setup(UStaticMesh* Mesh, const FLinearColor& Color, float InLifetime, bool bInShrinkWidthOnly, float LightIntensity)
{
	MeshComponent->SetStaticMesh(Mesh);
	if (UMaterialInterface* Base = LoadCached<UMaterialInterface>(ShapeMaterialPath))
	{
		Material = UMaterialInstanceDynamic::Create(Base, this);
		Material->SetVectorParameterValue(TEXT("Color"), Color);
		MeshComponent->SetMaterial(0, Material);
	}
	Lifetime = FMath::Max(InLifetime, 0.01f);
	bShrinkWidthOnly = bInShrinkWidthOnly;
	StartScale = GetActorScale3D();
	StartLightIntensity = LightIntensity;
	if (LightIntensity > 0.f)
	{
		Light->SetVisibility(true);
		Light->SetIntensity(LightIntensity);
		Light->SetLightColor(Color);
		Light->SetAttenuationRadius(600.f);
	}
	SetLifeSpan(Lifetime);
}

void AShotEffectActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float Remaining = FMath::Clamp(1.f - Age / Lifetime, 0.f, 1.f);
	FVector Scale = StartScale * Remaining;
	if (bShrinkWidthOnly)
	{
		Scale.Z = StartScale.Z;
	}
	SetActorScale3D(Scale.ComponentMax(FVector(UE_KINDA_SMALL_NUMBER)));
	if (StartLightIntensity > 0.f)
	{
		Light->SetIntensity(StartLightIntensity * Remaining);
	}
}

namespace ShotEffects
{
	void SpawnTracer(UWorld* World, const FVector& From, const FVector& To)
	{
		if (!ShouldSpawn(World))
		{
			return;
		}
		const FVector Delta = To - From;
		const float Length = Delta.Size();
		if (Length < 1.f)
		{
			return;
		}
		// The cylinder's axis is Z; stretch it from From to To.
		const FQuat Rotation = FRotationMatrix::MakeFromZ(Delta / Length).ToQuat();
		const float Width = 1.5f / ShapeSize;
		const FTransform Transform(Rotation, From + Delta * 0.5f, FVector(Width, Width, Length / ShapeSize));
		if (AShotEffectActor* Effect = SpawnEffect(World, Transform))
		{
			Effect->Setup(LoadCached<UStaticMesh>(CylinderPath), FLinearColor(1.f, 0.85f, 0.4f), 0.25f, true, 0.f);
		}
	}

	void SpawnWorldImpact(UWorld* World, const FVector& Location, const FVector& Normal)
	{
		if (!ShouldSpawn(World))
		{
			return;
		}
		if (AShotEffectActor* Effect = SpawnEffect(World, FTransform(FQuat::Identity, Location, FVector(12.f / ShapeSize))))
		{
			Effect->Setup(LoadCached<UStaticMesh>(SpherePath), FLinearColor(0.8f, 0.8f, 0.7f), 0.4f, false, 0.f);
		}
	}

	void SpawnBlood(UWorld* World, const FVector& Location, const FVector& Normal)
	{
		if (!ShouldSpawn(World))
		{
			return;
		}
		if (AShotEffectActor* Effect = SpawnEffect(World, FTransform(FQuat::Identity, Location, FVector(18.f / ShapeSize))))
		{
			Effect->Setup(LoadCached<UStaticMesh>(SpherePath), FLinearColor(0.6f, 0.f, 0.f), 0.6f, false, 0.f);
		}
	}

	void SpawnMuzzleFlash(UWorld* World, const FVector& Location, const FVector& Direction)
	{
		if (!ShouldSpawn(World))
		{
			return;
		}
		if (AShotEffectActor* Effect = SpawnEffect(World, FTransform(FQuat::Identity, Location, FVector(10.f / ShapeSize))))
		{
			Effect->Setup(LoadCached<UStaticMesh>(SpherePath), FLinearColor(1.f, 0.7f, 0.2f), 0.06f, false, 8000.f);
		}
	}
}

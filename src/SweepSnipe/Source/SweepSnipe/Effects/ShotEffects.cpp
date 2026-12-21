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
	const TCHAR* TrailMaterialPath = TEXT("/Game/SweepSnipe/Effects/M_ShotTrail.M_ShotTrail");

	// Bullet trail look: a thin white streak that lingers, spreads out and fades like smoke.
	constexpr float TrailLifetimeSeconds = 1.5f;
	constexpr float TrailWidthCm = 4.f;
	constexpr float TrailWidthGrowth = 3.f;
	constexpr float TrailStartOpacity = 0.55f;
	const FLinearColor TrailColor(1.f, 1.f, 1.f);
	// Next to the shooter's eye a spreading trail would fill the view, so its first stretch stays thin.
	constexpr float TrailNearLengthCm = 300.f;
	constexpr float TrailNearWidthCm = 0.6f;

	// Muzzle relative to the eye, along the aim: forward, right and down, in cm.
	constexpr float MuzzleForwardCm = 50.f;
	constexpr float MuzzleRightCm = 12.f;
	constexpr float MuzzleDownCm = 12.f;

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

void AShotEffectActor::SetupTrail(UStaticMesh* Mesh, UMaterialInterface* TrailMaterial, const FLinearColor& Color, float InLifetime, float InStartOpacity, float InWidthGrowth)
{
	MeshComponent->SetStaticMesh(Mesh);
	if (TrailMaterial)
	{
		Material = UMaterialInstanceDynamic::Create(TrailMaterial, this);
		Material->SetVectorParameterValue(TEXT("Color"), Color);
		Material->SetScalarParameterValue(TEXT("Opacity"), InStartOpacity);
		MeshComponent->SetMaterial(0, Material);
	}
	Lifetime = FMath::Max(InLifetime, 0.01f);
	StartScale = GetActorScale3D();
	bTrail = true;
	StartOpacity = InStartOpacity;
	WidthGrowth = InWidthGrowth;
	SetLifeSpan(Lifetime);
}

void AShotEffectActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float Remaining = FMath::Clamp(1.f - Age / Lifetime, 0.f, 1.f);
	if (bTrail)
	{
		// Spreads out quickly at first, then fades away.
		const float Spread = 1.f + (WidthGrowth - 1.f) * FMath::Sqrt(1.f - Remaining);
		SetActorScale3D(FVector(StartScale.X * Spread, StartScale.Y * Spread, StartScale.Z));
		if (Material)
		{
			Material->SetScalarParameterValue(TEXT("Opacity"), StartOpacity * Remaining * Remaining);
		}
		return;
	}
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
	FVector MuzzleLocation(const FVector& Origin, const FVector& Direction)
	{
		const FVector Forward = Direction.GetSafeNormal();
		FVector Right = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal();
		if (Right.IsNearlyZero())
		{
			Right = FVector::RightVector; // Aiming straight up or down.
		}
		const FVector Up = FVector::CrossProduct(Forward, Right);
		return Origin + Forward * MuzzleForwardCm + Right * MuzzleRightCm - Up * MuzzleDownCm;
	}

	void SpawnTrailSegment(UWorld* World, const FVector& From, const FVector& To, float WidthCm = TrailWidthCm, float Growth = TrailWidthGrowth)
	{
		const FVector Delta = To - From;
		const float Length = Delta.Size();
		if (Length < 1.f)
		{
			return;
		}
		// The cylinder's axis is Z; stretch it from From to To.
		const FQuat Rotation = FRotationMatrix::MakeFromZ(Delta / Length).ToQuat();
		const float Width = WidthCm / ShapeSize;
		const FTransform Transform(Rotation, From + Delta * 0.5f, FVector(Width, Width, Length / ShapeSize));
		if (AShotEffectActor* Effect = SpawnEffect(World, Transform))
		{
			UMaterialInterface* TrailMaterial = LoadCached<UMaterialInterface>(TrailMaterialPath);
			if (!TrailMaterial)
			{
				TrailMaterial = LoadCached<UMaterialInterface>(ShapeMaterialPath);
			}
			Effect->SetupTrail(LoadCached<UStaticMesh>(CylinderPath), TrailMaterial, TrailColor, TrailLifetimeSeconds, TrailStartOpacity, Growth);
		}
	}

	void SpawnTrail(UWorld* World, TConstArrayView<FVector> Path, bool bFromMuzzle)
	{
		if (!ShouldSpawn(World) || Path.Num() < 2)
		{
			return;
		}
		for (int32 Index = 0; Index + 1 < Path.Num(); ++Index)
		{
			FVector From = Path[Index];
			if (Index == 0 && bFromMuzzle)
			{
				// From the eye the trail would run straight down the view; start it at the rifle instead.
				From = MuzzleLocation(Path[0], Path[1] - Path[0]);
				const FVector Delta = Path[1] - From;
				if (Delta.Size() > TrailNearLengthCm)
				{
					const FVector Split = From + Delta.GetSafeNormal() * TrailNearLengthCm;
					SpawnTrailSegment(World, From, Split, TrailNearWidthCm, 1.f);
					From = Split;
				}
			}
			SpawnTrailSegment(World, From, Path[Index + 1]);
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

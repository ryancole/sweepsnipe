// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/ShotEffects.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Effects/BulletMark.h"
#include "Effects/PlasmaSmoke.h"
#include "Effects/ShotTrail.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Player/SweepSnipeCharacter.h"
#include "Settings/SweepSnipeSettings.h"

namespace
{
	const TCHAR* SpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* ShapeMaterialPath = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");
	const TCHAR* TrailMaterialPath = TEXT("/Game/SweepSnipe/Effects/M_ShotTrail.M_ShotTrail");

	// Next to the shooter's eye a full-size trail would fill the view, so its first stretch stays thin.
	constexpr float TrailNearLengthCm = 300.f;
	constexpr float TrailNearWidthCm = 0.6f;

	// Where shots start when no rifle is in view, relative to the eye, along the aim: forward, right and down, in cm.
	constexpr float MuzzleForwardCm = 50.f;
	constexpr float MuzzleRightCm = 12.f;
	constexpr float MuzzleDownCm = 12.f;

	/** The furthest along a shot's first stretch that it may start, so there's always some way left to go. */
	constexpr double MuzzleMaxAlong = 0.8;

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

	void SpawnSmoke(UWorld* World, const FVector& Location, TConstArrayView<SweepSnipe::PlasmaSmoke::FPuff> Puffs)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		if (APlasmaSmokeActor* Cloud = World->SpawnActor<APlasmaSmokeActor>(APlasmaSmokeActor::StaticClass(), FTransform(Location), Params))
		{
			Cloud->Setup(Puffs);
		}
	}

	/** Slow enough to stay by the muzzle. */
	constexpr float MuzzleFlashSpeedCm = 450.f;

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

void AShotEffectActor::Setup(UStaticMesh* Mesh, const FLinearColor& Color, float InLifetime, bool bInShrinkWidthOnly, float LightIntensity, float LightRadius)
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
		Light->SetAttenuationRadius(LightRadius);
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
	FVector MuzzleLocation(const AActor* Shooter, const FVector& Start, const FVector& End)
	{
		const FVector Forward = (End - Start).GetSafeNormal();
		const ASweepSnipeCharacter* Character = Cast<ASweepSnipeCharacter>(Shooter);
		FVector Muzzle;
		if (Character && Character->GetShownMuzzle(Muzzle))
		{
			// The barrel may reach past what the bullet hits. Nearer the eye on the same line, it's still at the muzzle on the shooter's screen.
			const double Along = FVector::DotProduct(Muzzle - Start, Forward);
			const double MaxAlong = FVector::Dist(Start, End) * MuzzleMaxAlong;
			return Along > MaxAlong ? Start + (Muzzle - Start) * (MaxAlong / Along) : Muzzle;
		}
		FVector Right = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal();
		if (Right.IsNearlyZero())
		{
			Right = FVector::RightVector; // Aiming straight up or down.
		}
		const FVector Up = FVector::CrossProduct(Forward, Right);
		return Start + Forward * MuzzleForwardCm + Right * MuzzleRightCm - Up * MuzzleDownCm;
	}

	void SpawnTrail(UWorld* World, TConstArrayView<FVector> Path, const TOptional<FVector>& Muzzle)
	{
		using namespace SweepSnipe::ShotTrail;

		if (!ShouldSpawn(World) || Path.Num() < 2)
		{
			return;
		}
		FParams Params = FParams::FromSettings(USweepSnipeSettings::Get());
		TArray<FVector> Points(Path);
		if (Muzzle)
		{
			// From the eye the trail would run straight down the view; start it at the rifle instead.
			Points[0] = *Muzzle;
			Params.NearLengthCm = TrailNearLengthCm;
			Params.NearWidthCm = TrailNearWidthCm;
		}
		else
		{
			// The projectile sets off a tick after the shot, but the smoke along the hitscan range takes longer than that to
			// catch up with it. Wait for it, or this would run ahead.
			const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
			Params.StartSeconds = FMath::Max(Settings.HitscanRangeCm() / FMath::Max(Settings.ProjectileSpeedCm(), 1.f) - Settings.SimTickSeconds(), 0.f);
			Params.StartCm = 0.f; // It carries on from smoke that's already there.
		}

		FRandomStream Random(FMath::Rand32());
		TArray<FTrailPoint> TrailPoints = BuildPoints(Points, Params, Random);
		if (TrailPoints.IsEmpty())
		{
			return;
		}
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SpawnParams.ObjectFlags |= RF_Transient;
		if (AShotTrailActor* Trail = World->SpawnActor<AShotTrailActor>(AShotTrailActor::StaticClass(), FTransform(Points[0]), SpawnParams))
		{
			Trail->Setup(MoveTemp(TrailPoints), Params, LoadCached<UMaterialInterface>(TrailMaterialPath));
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
		ABulletMark::Place(World, Location, Normal);
	}

	void SpawnMuzzleFlash(UWorld* World, const FVector& Location, const FVector& Direction)
	{
		if (!ShouldSpawn(World))
		{
			return;
		}
		if (AShotEffectActor* Light = SpawnEffect(World, FTransform(Location)))
		{
			Light->Setup(nullptr, FLinearColor(1.f, 0.7f, 0.2f), 0.06f, false, 8000.f);
		}
		FRandomStream Random(FMath::Rand32());
		SpawnSmoke(World, Location, SweepSnipe::PlasmaSmoke::BuildMuzzleFlash(FVector3f(Direction), MuzzleFlashSpeedCm, Random));
	}

	void SpawnExplosion(UWorld* World, const FVector& Location, float Radius, float Seconds, const FLinearColor& Color)
	{
		if (!ShouldSpawn(World))
		{
			return;
		}
		// The flash's light: an effect with nothing to show but that.
		if (AShotEffectActor* Flash = SpawnEffect(World, FTransform(Location)))
		{
			Flash->Setup(nullptr, FMath::Lerp(Color, FLinearColor::White, 0.3f), 0.35f, false, 60000.f, Radius * 4.f);
		}
		FRandomStream Random(FMath::Rand32());
		SpawnSmoke(World, Location, SweepSnipe::PlasmaSmoke::BuildExplosion(Radius, Seconds, Color, Random));
	}

	void SpawnBackblast(UWorld* World, const FVector& Location, const FVector& Direction)
	{
		if (ShouldSpawn(World))
		{
			FRandomStream Random(FMath::Rand32());
			SpawnSmoke(World, Location, SweepSnipe::PlasmaSmoke::BuildBackblast(FVector3f(Direction), Random));
		}
	}
}

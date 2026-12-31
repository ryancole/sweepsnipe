// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/ShellCasing.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Effects/ShotAudio.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Settings/SweepSnipeSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogShellCasing, Log, All);

namespace
{
	/** Fits SM_Casing, which is 9.9 cm long. */
	constexpr float CasingRadiusCm = 1.f;
	constexpr float CasingHalfLengthCm = 4.95f;

	constexpr float CasingMassKg = 0.055f;
	constexpr float CasingBounciness = 0.4f;
	constexpr float CasingFriction = 0.6f;

	/** Stops it rolling forever: a capsule on flat ground has nothing else to slow it. */
	constexpr float CasingAngularDamping = 1.5f;

	/** Gap kept from a wall between the eye and the port. */
	constexpr float WallGapCm = 6.f;

	/** Knocks softer than this (cm/s) are silent: lying still or rolling. */
	constexpr float ClinkMinSpeed = 60.f;

	/** A knock this hard (cm/s) plays at full volume. */
	constexpr float ClinkFullSpeed = 500.f;

	/** Shortest time between clinks, as both ends of a casing land almost together. */
	constexpr double ClinkMinInterval = 0.06;
}

const FVector AShellCasing::EjectionPort(15.3f, 3.6f, 5.4f);

AShellCasing::AShellCasing()
{
	PrimaryActorTick.bCanEverTick = false;
	SetReplicates(false);

	// A PhysicsBody, which bullets and grenades don't trace.
	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->InitCapsuleSize(CasingRadiusCm, CasingHalfLengthCm);
	Capsule->SetCollisionObjectType(ECC_PhysicsBody);
	Capsule->SetCollisionResponseToAllChannels(ECR_Ignore);
	Capsule->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Capsule->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Capsule->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	Capsule->SetGenerateOverlapEvents(false);
	Capsule->SetCanEverAffectNavigation(false);
	Capsule->SetAngularDamping(CasingAngularDamping);
	Capsule->BodyInstance.bUseCCD = true; // Small enough to fall through thin floors otherwise.
	Capsule->SetNotifyRigidBodyCollision(true);
	Capsule->OnComponentHit.AddDynamic(this, &AShellCasing::OnHit);
	SetRootComponent(Capsule);

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Capsule);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->bReceivesDecals = false;

	Material = CreateDefaultSubobject<UPhysicalMaterial>(TEXT("Material"));
	Material->Friction = CasingFriction;
	Material->Restitution = CasingBounciness;
	Material->bOverrideRestitutionCombineMode = true;
	Material->RestitutionCombineMode = EFrictionCombineMode::Max;
}

void AShellCasing::OnHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit)
{
	const float Speed = NormalImpulse.Size() / CasingMassKg;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Speed < ClinkMinSpeed || Now - LastClinkTime < ClinkMinInterval)
	{
		return;
	}
	LastClinkTime = Now;
	UE_LOG(LogShellCasing, Verbose, TEXT("%s clinks at %.0f cm/s"), *GetName(), Speed);
	ShotAudio::PlayAt(GetWorld(), USweepSnipeSettings::Get().CasingBounceSound, GetActorLocation(), FMath::Min(Speed / ClinkFullSpeed, 1.f), FMath::FRandRange(0.92f, 1.08f));
}

void AShellCasing::Eject(UWorld* World, const FTransform& Port, const FVector& Eye, const FVector& ShooterVelocity)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	if (!World || World->GetNetMode() == NM_DedicatedServer || Settings.CasingSeconds <= 0.f)
	{
		return;
	}
	UStaticMesh* Asset = Cast<UStaticMesh>(Settings.CasingMesh.TryLoad());
	if (!Asset)
	{
		return;
	}

	FVector Location = Port.GetLocation();
	FHitResult Wall;
	if (World->LineTraceSingleByObjectType(Wall, Eye, Location, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(SweepSnipeCasing), false)))
	{
		Location = Wall.ImpactPoint + Wall.ImpactNormal * WallGapCm;
	}

	// It lies in the chamber along the barrel, mouth (+Z) forward.
	const FQuat Rotation = Port.GetRotation();
	const FQuat Lying = Rotation * FQuat::FindBetweenNormals(FVector::UpVector, FVector::ForwardVector);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	AShellCasing* Casing = World->SpawnActor<AShellCasing>(StaticClass(), FTransform(Lying, Location), Params);
	if (!Casing)
	{
		return;
	}
	Casing->SetLifeSpan(Settings.CasingSeconds);
	Casing->Mesh->SetStaticMesh(Asset);

	const float Variation = Settings.CasingVariation;
	auto Vary = [Variation](double Value) { return Value * FMath::FRandRange(1.f - Variation, 1.f + Variation); };
	const FVector Throw(Vary(Settings.CasingEjectVelocity.X), Vary(Settings.CasingEjectVelocity.Y), Vary(Settings.CasingEjectVelocity.Z));
	// The extractor lets go of the base last, so it turns end over end, mostly about the rifle's vertical.
	const FVector SpinAxis = (FVector::UpVector + FMath::VRand() * Variation).GetSafeNormal();

	UCapsuleComponent* Body = Casing->Capsule;
	Body->SetPhysMaterialOverride(Casing->Material);
	Body->SetMassOverrideInKg(NAME_None, CasingMassKg);
	Body->SetSimulatePhysics(true);
	Body->SetPhysicsLinearVelocity(ShooterVelocity + Rotation.RotateVector(Throw));
	Body->SetPhysicsAngularVelocityInDegrees(Rotation.RotateVector(SpinAxis) * Vary(Settings.CasingSpinDegrees));
}

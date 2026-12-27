// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapons/ItemPickup.h"
#include "Combat/Knock.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Player/SweepSnipeCharacter.h"
#include "Settings/SweepSnipeSettings.h"

namespace
{
	/** How far above or below a player's body it can be and still be taken. */
	constexpr float VerticalReachCm = 30.f;

	constexpr float Friction = 0.8f;
	constexpr float Bounciness = 0.25f;
	/** Rolling and spinning die down, or something round would never stop. */
	constexpr float AngularDamping = 1.5f;
	constexpr float MaxSpinDegrees = 900.f;
	/** How fast (cm/s) it's squeezed out of a wall it was dropped in. */
	constexpr float MaxDepenetrationSpeed = 150.f;
	/** Slower than this (cm/s) it's lying on something. */
	constexpr float LyingSpeed = 5.f;
}

AItemPickup::AItemPickup()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(true);
	FRepMovement& Movement = GetReplicatedMovement_Mutable();
	Movement.LocationQuantizationLevel = EVectorQuantization::RoundTwoDecimals; // It lies in plain sight for minutes.
	Movement.RotationQuantizationLevel = ERotatorQuantization::ShortComponents;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); // Until StartPhysics.
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->bReceivesDecals = false;
	SetRootComponent(Mesh);

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Mesh);
	Glow->SetCastShadows(false);

	PhysicalMaterial = CreateDefaultSubobject<UPhysicalMaterial>(TEXT("Material"));
	PhysicalMaterial->Friction = Friction;
	PhysicalMaterial->Restitution = Bounciness;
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
			It->ReturnHome();
			It->SetAvailable(true);
		}
	}
}

void AItemPickup::BeginPlay()
{
	Super::BeginPlay();
	Home = GetActorTransform();
	Mesh->SetStaticMesh(Cast<UStaticMesh>(GetMeshAsset().TryLoad())); // Construction only runs in the editor for placed ones.
	StartPhysics();
	PlaceGlow();
	OnRep_Available();
}

void AItemPickup::StartPhysics()
{
	// Set here, not in the constructor: collision settings don't reliably survive in a placed actor. A PhysicsBody, which
	// neither bullets and grenades nor players' movement trace.
	Mesh->SetCollisionObjectType(ECC_PhysicsBody);
	Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	Mesh->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Mesh->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetUseCCD(true);
	Mesh->SetPhysMaterialOverride(PhysicalMaterial);
	Mesh->SetMassOverrideInKg(NAME_None, GetMassKg());
	Mesh->SetAngularDamping(AngularDamping);
	Mesh->SetSimulatePhysics(true);
	Mesh->SetPhysicsMaxAngularVelocityInDegrees(MaxSpinDegrees);
	Mesh->BodyInstance.SetMaxDepenetrationVelocity(MaxDepenetrationSpeed);
	if (!IsDropped())
	{
		Mesh->PutRigidBodyToSleep(); // It stays exactly where the map has it until something hits it.
	}
}

void AItemPickup::PlaceGlow()
{
	Glow->SetWorldLocation(GetActorLocation() + FVector(0.0, 0.0, GlowLiftCm));
}

bool AItemPickup::IsOnLine(const FVector& From, const FVector& To, FVector& OutAt) const
{
	FHitResult Hit;
	if (!bAvailable || !Mesh->LineTraceComponent(Hit, From, To, FCollisionQueryParams(SCENE_QUERY_STAT(SweepSnipePickupShot), /*bTraceComplex*/ false)))
	{
		return false;
	}
	OutAt = Hit.ImpactPoint;
	return true;
}

FVector AItemPickup::GetMiddle() const
{
	return Mesh->Bounds.Origin;
}

void AItemPickup::Push(const FVector& Impulse, const FVector& At)
{
	if (!bAvailable || !Mesh->IsSimulatingPhysics())
	{
		return;
	}
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const float MassKg = GetMassKg();
	const bool bLying = Mesh->GetPhysicsLinearVelocity().SizeSquared() < FMath::Square(LyingSpeed);
	Mesh->WakeAllRigidBodies();
	Mesh->AddImpulseAtLocation(SweepSnipe::Knock::VelocityFrom(Impulse, MassKg, Settings.KnockMaxSpeed, bLying) * MassKg, At);
	ReturnTime = GetWorld()->GetTimeSeconds() + Settings.PickupReturnSeconds;
	ForceNetUpdate();
}

void AItemPickup::ReturnHome()
{
	ReturnTime = -1.0;
	SetActorLocationAndRotation(Home.GetLocation(), Home.GetRotation(), false, nullptr, ETeleportType::ResetPhysics);
	Mesh->SetPhysicsLinearVelocity(FVector::ZeroVector);
	Mesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	Mesh->PutRigidBodyToSleep();
	ForceNetUpdate();
}

void AItemPickup::OnRep_ReplicatedMovement()
{
	Super::OnRep_ReplicatedMovement();
	const FRepMovement& Movement = GetReplicatedMovement();
	if (Movement.bRepPhysics && Movement.bSimulatedPhysicSleep)
	{
		// Come to rest. The engine lets a client's copy fall asleep a few centimetres off, or hanging over the ground.
		SetActorLocationAndRotation(FRepMovement::RebaseOntoLocalOrigin(Movement.Location, this), Movement.Rotation, false, nullptr, ETeleportType::ResetPhysics);
		Mesh->SetPhysicsLinearVelocity(FVector::ZeroVector);
		Mesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		Mesh->PutRigidBodyToSleep();
	}
}

void AItemPickup::FellOutOfWorld(const UDamageType& DamageType)
{
	if (IsDropped())
	{
		Super::FellOutOfWorld(DamageType);
	}
	else
	{
		ReturnTime = 0.0; // On the next tick.
	}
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
	if (GetNetMode() != NM_DedicatedServer)
	{
		PlaceGlow();
	}
	if (!HasAuthority())
	{
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (ReturnTime >= 0.0 && Now >= ReturnTime && !IsDropped())
	{
		ReturnHome();
	}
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
		ReturnHome(); // Unseen.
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

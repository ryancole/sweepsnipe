// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/SurgeVent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Effects/ParticleEffects.h"
#include "Effects/ShotAudio.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Player/LocalPlayer.h"
#include "Settings/SweepSnipeSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogSurgeVent, Log, All);

namespace
{
	/** Feet this far above or below the grating (cm) are still on it. */
	constexpr double ReachUp = 40.0;
}

ASurgeVent::ASurgeVent()
{
	bReplicates = true;
	bAlwaysRelevant = true; // Heard from far off, and by whoever watches a replay.
	SetNetUpdateFrequency(1.f); // Nothing about it changes.
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Jet = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Jet"));
	Jet->SetupAttachment(RootComponent);
	Jet->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Jet->SetCanEverAffectNavigation(false);
	Jet->SetCastShadow(false);
}

void ASurgeVent::BeginPlay()
{
	Super::BeginPlay();
	Jet->SetStaticMesh(JetMesh);
}

FVector ASurgeVent::ThrowVelocity(const FVector& From, const FVector& To, double Rise, double Gravity)
{
	if (Gravity <= 0.0)
	{
		return FVector::ZeroVector;
	}
	const double Top = FMath::Max(From.Z, To.Z) + FMath::Max(Rise, 1.0);
	const double Up = FMath::Sqrt(2.0 * Gravity * (Top - From.Z));
	const double Seconds = Up / Gravity + FMath::Sqrt(2.0 * (Top - To.Z) / Gravity);
	return FVector((To.X - From.X) / Seconds, (To.Y - From.Y) / Seconds, Up);
}

ASurgeVent* ASurgeVent::FindAt(const UWorld& World, const FVector& Feet)
{
	for (TActorIterator<ASurgeVent> It(&World); It; ++It)
	{
		const FVector Offset = Feet - It->GetActorLocation();
		if (Offset.SizeSquared2D() < FMath::Square(It->Radius) && FMath::Abs(Offset.Z) < ReachUp)
		{
			return *It;
		}
	}
	return nullptr;
}

void ASurgeVent::NotifyThrown(const ACharacter& Who)
{
	if (HasAuthority())
	{
		UE_LOG(LogSurgeVent, Verbose, TEXT("%s throws %s to %s"), *GetName(), *Who.GetName(), *GetTarget().ToCompactString());
		Multicast_Thrown(&Who);
	}
	else if (SweepSnipe::IsLocalHuman(&Who))
	{
		PlayThrow();
	}
}

void ASurgeVent::Multicast_Thrown_Implementation(const ACharacter* Who)
{
	// Whoever was thrown heard it at once.
	if (HasAuthority() || !SweepSnipe::IsLocalHuman(Who))
	{
		PlayThrow();
	}
}

void ASurgeVent::PlayThrow() const
{
	ShotAudio::PlayAt(GetWorld(), USweepSnipeSettings::Get().VentSound, GetActorLocation(), 1.f, FMath::FRandRange(0.96f, 1.04f));
	ParticleEffects::PlayVent(GetWorld(), GetActorLocation(), GetThrow(GetActorLocation(), -GetWorld()->GetGravityZ()).GetSafeNormal());
}

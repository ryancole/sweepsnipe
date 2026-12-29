// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Ropeway.h"
#include "Algo/BinarySearch.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"

namespace
{
	/** A client this far off the server's clock (seconds) jumps to it; otherwise it eases over. */
	constexpr double MaxEaseSeconds = 1.0;
	constexpr double EaseRate = 2.0;
}

ARopeway::ARopeway()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ARopeway::BeginPlay()
{
	Super::BeginPlay();
	MeasurePath();
	if (!CarMesh || GetLength() <= 0.0)
	{
		return;
	}
	for (int32 Index = 0; Index < NumCars; ++Index)
	{
		UStaticMeshComponent* Car = NewObject<UStaticMeshComponent>(this);
		Car->SetMobility(EComponentMobility::Movable);
		Car->SetStaticMesh(CarMesh);
		Car->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
		Car->SetCanEverAffectNavigation(false);
		Car->SetupAttachment(RootComponent);
		Car->RegisterComponent();
		Cars.Add(Car);
	}
	PlaceCars();
}

void ARopeway::MeasurePath()
{
	Distances.Reset();
	if (Path.Num() < 2)
	{
		return;
	}
	double Sum = 0.0;
	Distances.Add(0.0);
	for (int32 Index = 0; Index < Path.Num(); ++Index)
	{
		Sum += FVector::Dist(Path[Index], Path[(Index + 1) % Path.Num()]);
		Distances.Add(Sum);
	}
}

FTransform ARopeway::GetCarTransform(double Distance) const
{
	const double Length = GetLength();
	if (Length <= 0.0)
	{
		return FTransform::Identity;
	}
	double Along = FMath::Fmod(Distance, Length);
	Along = Along < 0.0 ? Along + Length : Along;
	const int32 Index = FMath::Clamp(int32(Algo::UpperBound(Distances, Along)) - 1, 0, Path.Num() - 1);
	const FVector& From = Path[Index];
	const FVector& To = Path[(Index + 1) % Path.Num()];
	const double Alpha = (Along - Distances[Index]) / FMath::Max(Distances[Index + 1] - Distances[Index], UE_DOUBLE_SMALL_NUMBER);
	const FRotator Facing(0.0, (To - From).Rotation().Yaw, 0.0);
	return FTransform(Facing, FMath::Lerp(From, To, Alpha));
}

void ARopeway::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	const double Server = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	Clock += DeltaSeconds;
	const double Off = Server - Clock;
	Clock = Clock < 0.0 || HasAuthority() || FMath::Abs(Off) > MaxEaseSeconds ? Server : Clock + Off * FMath::Min(1.0, EaseRate * DeltaSeconds);
	PlaceCars();
}

void ARopeway::PlaceCars()
{
	for (int32 Index = 0; Index < Cars.Num(); ++Index)
	{
		Cars[Index]->SetRelativeTransform(GetCarTransform(FMath::Max(Clock, 0.0) * Speed + GetLength() * Index / Cars.Num()));
	}
}

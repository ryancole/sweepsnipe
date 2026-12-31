// Copyright Epic Games, Inc. All Rights Reserved.

#include "Bot/BotNavigationSubsystem.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "HAL/PlatformTime.h"
#include "NavigationData.h"
#include "Navigation/NavLinkProxy.h"
#include "NavigationSystem.h"
#include "World/SurgeVent.h"

DEFINE_LOG_CATEGORY_STATIC(LogBotNavigation, Log, All);

namespace
{
	/** The build is only asked for on the navigation system's next tick, so it isn't done before this long. */
	constexpr double MinBuildSeconds = 0.25;
	/** Bots then walk straight at things rather than never turning up. */
	constexpr double MaxBuildSeconds = 60.0;

	/** No piece of a level is bigger than this. */
	constexpr double MaxPieceCm = 200000.0;

	/** How far off the ground a point can be and still mean the ground below it. */
	const FVector ProjectExtent(150.0, 150.0, 300.0);
}

ABotNavigationBounds::ABotNavigationBounds(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetupAttachment(GetRootComponent());
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Box->SetCanEverAffectNavigation(false);
}

bool UBotNavigationSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

UNavigationSystemV1* UBotNavigationSubsystem::GetNavigation() const
{
	return FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
}

ANavigationData* UBotNavigationSubsystem::GetNavData() const
{
	const UNavigationSystemV1* Navigation = GetNavigation();
	return Navigation ? Navigation->GetDefaultNavDataInstance() : nullptr;
}

void UBotNavigationSubsystem::Build()
{
	if (BuildStartTime >= 0.0)
	{
		return;
	}
	BuildStartTime = FPlatformTime::Seconds();

	// Everything a player can stand on or bump into.
	FBox Level(ForceInit);
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->IsA<APawn>())
		{
			continue;
		}
		It->ForEachComponent<UPrimitiveComponent>(false, [&Level](const UPrimitiveComponent* Component)
		{
			if (Component->IsRegistered() && Component->GetCollisionObjectType() == ECC_WorldStatic && Component->IsCollisionEnabled()
				&& Component->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block && Component->IsNavigationRelevant())
			{
				if (Component->Bounds.SphereRadius > MaxPieceCm)
				{
					// Effects drawn everywhere say they're this big, whatever they collide with.
					UE_LOG(LogBotNavigation, Log, TEXT("Ignoring %s"), *Component->GetFullName());
					return;
				}
				Level += Component->Bounds.GetBox();
			}
		});
	}
	if (!Level.IsValid || !GetNavigation())
	{
		UE_LOG(LogBotNavigation, Warning, TEXT("Nothing to walk on in %s"), *GetWorld()->GetMapName());
		bReady = true;
		return;
	}

	Level = Level.ExpandBy(200.0);
	const FTransform Middle(Level.GetCenter());
	ABotNavigationBounds* Bounds = GetWorld()->SpawnActorDeferred<ABotNavigationBounds>(ABotNavigationBounds::StaticClass(), Middle);
	Bounds->Box->SetBoxExtent(Level.GetExtent());
	Bounds->FinishSpawning(Middle);
	GetNavigation()->OnNavigationBoundsUpdated(Bounds); // It registered with the size it had before.

	// A surge vent is a way from one place to another: whoever walks to its middle is thrown.
	for (TActorIterator<ASurgeVent> It(GetWorld()); It; ++It)
	{
		const FTransform At = It->GetActorTransform();
		ANavLinkProxy* Link = GetWorld()->SpawnActorDeferred<ANavLinkProxy>(ANavLinkProxy::StaticClass(), At);
		Link->PointLinks = { FNavigationLink(FVector::ZeroVector, It->Target) };
		if (!It->DropFrom.Equals(It->DropTo))
		{
			Link->PointLinks.Add(FNavigationLink(It->DropFrom, It->DropTo));
		}
		for (FNavigationLink& Way : Link->PointLinks)
		{
			Way.Direction = ENavLinkDirection::LeftToRight;
		}
		Link->FinishSpawning(At);
	}
	UE_LOG(LogBotNavigation, Log, TEXT("Building navigation for %s, %s"), *GetWorld()->GetMapName(), *Level.GetSize().ToCompactString());
}

bool UBotNavigationSubsystem::IsReady()
{
	if (bReady || BuildStartTime < 0.0)
	{
		return bReady;
	}
	const double Seconds = FPlatformTime::Seconds() - BuildStartTime;
	FNavLocation Somewhere;
	const bool bBuilt = Seconds >= MinBuildSeconds && GetNavData() && !GetNavigation()->IsNavigationBuildInProgress() && GetNavigation()->GetRandomPoint(Somewhere);
	if (bBuilt)
	{
		UE_LOG(LogBotNavigation, Log, TEXT("Navigation ready after %.1f s"), Seconds);
	}
	else if (Seconds > MaxBuildSeconds)
	{
		UE_LOG(LogBotNavigation, Warning, TEXT("No navigation after %.0f s; bots will walk straight"), Seconds);
	}
	bReady = bBuilt || Seconds > MaxBuildSeconds;
	return bReady;
}

bool UBotNavigationSubsystem::Project(const FVector& Point, FVector& OutPoint) const
{
	FNavLocation Location;
	const ANavigationData* Data = GetNavData();
	if (!Data || !GetNavigation()->ProjectPointToNavigation(Point, Location, ProjectExtent, Data))
	{
		return false;
	}
	OutPoint = Location.Location;
	return true;
}

bool UBotNavigationSubsystem::FindPath(const FVector& From, const FVector& To, TArray<FVector>& OutPoints) const
{
	OutPoints.Reset();
	FVector Start, End;
	if (!Project(From, Start) || !Project(To, End))
	{
		return false;
	}
	FPathFindingQuery Query(this, *GetNavData(), Start, End);
	Query.SetAllowPartialPaths(true);
	const FPathFindingResult Result = GetNavigation()->FindPathSync(Query);
	if (!Result.IsSuccessful() || !Result.Path.IsValid())
	{
		return false;
	}
	for (const FNavPathPoint& Point : Result.Path->GetPathPoints())
	{
		OutPoints.Add(Point.Location);
	}
	return OutPoints.Num() > 1;
}

bool UBotNavigationSubsystem::IsWalkable(const FVector& Point) const
{
	// Right here, not on the ground below.
	FNavLocation Location;
	const ANavigationData* Data = GetNavData();
	return !Data || GetNavigation()->ProjectPointToNavigation(Point, Location, FVector(40.0, 40.0, 60.0), Data);
}

bool UBotNavigationSubsystem::RandomPoint(const FVector& Center, float Radius, FVector& OutPoint) const
{
	FNavLocation Location;
	ANavigationData* Data = GetNavData();
	FVector Ground;
	if (!Data || !Project(Center, Ground) || !GetNavigation()->GetRandomReachablePointInRadius(Ground, Radius, Location, Data))
	{
		return false;
	}
	OutPoint = Location.Location;
	return true;
}

bool UBotNavigationSubsystem::CanWalkStraight(const FVector& From, const FVector& To) const
{
	const ANavigationData* Data = GetNavData();
	FVector Start;
	if (!Data)
	{
		return true;
	}
	FVector Hit;
	return Project(From, Start) && !Data->Raycast(Start, To, Hit, nullptr);
}

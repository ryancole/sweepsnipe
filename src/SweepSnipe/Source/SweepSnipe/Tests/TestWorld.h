// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Range/SweepSnipeDummy.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SweepSnipeTests
{
	/** A real game world with a floor, for tests that need actors. */
	struct FTestWorld
	{
		UWorld* World = nullptr;

		FTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SweepSnipeTest"));
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay(); // Usually the game mode's job; there isn't one.
			Box(FVector(0, 0, -50), FVector(100, 100, 1));
		}

		~FTestWorld()
		{
			// Otherwise garbage collection ends play for the actors later, in a dead world.
			World->EndPlay(EEndPlayReason::Quit);
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		void Box(const FVector& Center, const FVector& Scale)
		{
			AStaticMeshActor* Actor = World->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform(FQuat::Identity, Center, Scale));
			Actor->SetMobility(EComponentMobility::Movable); // Static ones refuse a mesh once spawned.
			Actor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Actor->FinishSpawning(FTransform(FQuat::Identity, Center, Scale));
		}

		ASweepSnipeDummy* Dummy(const FVector& Feet)
		{
			return World->SpawnActor<ASweepSnipeDummy>(Feet + FVector(0, 0, 91), FRotator::ZeroRotator);
		}

		void Run(float Seconds)
		{
			for (float Time = 0.f; Time < Seconds; Time += 1.f / 60.f)
			{
				World->Tick(LEVELTICK_All, 1.f / 60.f);
				++GFrameCounter;
			}
		}
	};
}

#endif

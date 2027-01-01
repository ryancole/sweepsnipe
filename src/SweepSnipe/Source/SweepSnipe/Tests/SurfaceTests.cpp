// Copyright Epic Games, Inc. All Rights Reserved.

#include "AssetCompilingManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Effects/Surface.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/BodySetup.h"
#include "Settings/SweepSnipeSettings.h"
#include "Tests/TestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SweepSnipeSurfaceTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** Cloud and water, which bullets go through. */
	bool IsSolid(const FString& Mesh)
	{
		return Mesh != TEXT("SM_Ropeway_CloudSea") && Mesh != TEXT("SM_Spillway_Water");
	}
}

using namespace SweepSnipeSurfaceTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurfaceFindTest, "SweepSnipe.World.Surfaces.Found", TestFlags)
bool FSurfaceFindTest::RunTest(const FString& Parameters)
{
	SweepSnipeTests::FTestWorld Test;
	auto Found = [&Test](const TCHAR* Mesh, double At)
	{
		UStaticMesh* Loaded = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/SweepSnipe/Props/%s.%s"), Mesh, Mesh));
		FAssetCompilingManager::Get().FinishAllCompilation(); // Until it's built there's nothing to hit.
		// Shot from above, as a bullet would.
		AStaticMeshActor* Actor = Test.World->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform(FVector(At, 0, 0)));
		Actor->SetMobility(EComponentMobility::Movable);
		Actor->GetStaticMeshComponent()->SetStaticMesh(Loaded);
		Actor->FinishSpawning(FTransform(FVector(At, 0, 0)));
		Test.Run(0.05f); // Traces know new physical materials from the next step of the physics.
		FHitResult Hit;
		const bool bHit = Actor->GetStaticMeshComponent()->LineTraceComponent(Hit, FVector(At + 5, 5, 2000), FVector(At + 5, 5, 0), FCollisionQueryParams(NAME_None, true));
		return bHit ? SweepSnipe::FindSurface(*Test.World, Hit.ImpactPoint, Hit.ImpactNormal) : ESurface(0);
	};
	TestTrue(TEXT("A crate is wood"), Found(TEXT("SM_Prop_Crate"), 2000) == ESurface::Wood);
	TestTrue(TEXT("A container is metal"), Found(TEXT("SM_Prop_Container"), 4000) == ESurface::Metal);
	TestTrue(TEXT("A boulder is stone"), Found(TEXT("SM_Prop_Boulder"), -3000) == ESurface::Stone);
	TestTrue(TEXT("What doesn't say is stone"), SweepSnipe::FindSurface(*Test.World, FVector::ZeroVector, FVector::UpVector) == ESurface::Stone);
	TestTrue(TEXT("A foot finds the ground under it a little lower"), SweepSnipe::FindSurface(*Test.World, FVector(2005, 5, 150), FVector::UpVector, 45.0) == ESurface::Wood);
	TestTrue(TEXT("So is nothing at all"), SweepSnipe::FindSurface(*Test.World, FVector(0, 0, 900), FVector::UpVector) == ESurface::Stone);

	for (const ESurface Surface : { ESurface::Stone, ESurface::Metal, ESurface::Wood, ESurface::Earth })
	{
		TestFalse(TEXT("It's seen"), SweepSnipe::GetBulletImpact(Surface).Effect.IsNull());
		TestFalse(TEXT("And heard"), SweepSnipe::GetBulletImpact(Surface).Sounds.IsEmpty());
		TestFalse(TEXT("So are steps"), SweepSnipe::GetFootsteps(Surface).IsEmpty());
	}
	return true;
}

/** Fails for a map or prop that was built again without running scripts/set-surfaces.ps1 after. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurfaceTaggedTest, "SweepSnipe.World.Surfaces.Tagged", TestFlags)
bool FSurfaceTaggedTest::RunTest(const FString& Parameters)
{
	TArray<FAssetData> Assets;
	FARFilter Filter;
	Filter.PackagePaths = { TEXT("/Game/SweepSnipe/Maps"), TEXT("/Game/SweepSnipe/Props") };
	Filter.bRecursivePaths = true;
	Filter.ClassPaths = { UStaticMesh::StaticClass()->GetClassPathName() };
	FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().GetAssets(Filter, Assets);
	int32 Num = 0;
	TSet<EPhysicalSurface> Seen;
	for (const FAssetData& Asset : Assets)
	{
		const UStaticMesh* Mesh = Cast<UStaticMesh>(Asset.GetAsset());
		if (!Mesh || !Mesh->ComplexCollisionMesh || !IsSolid(Mesh->GetName()))
		{
			continue;
		}
		++Num;
		FTriMeshCollisionData Triangles;
		Mesh->ComplexCollisionMesh->GetPhysicsTriMeshData(&Triangles, true);
		TSet<uint16> Slots(Triangles.MaterialIndices);
		TestTrue(*(Mesh->GetName() + TEXT(" can be hit")), Slots.Num() > 0);
		for (const uint16 Slot : Slots)
		{
			// The engine looks a triangle's number up in the materials of what's drawn.
			const UMaterialInterface* Material = Mesh->GetMaterial(Slot);
			const EPhysicalSurface Surface = UPhysicalMaterial::DetermineSurfaceType(Material ? Material->GetPhysicalMaterial() : nullptr);
			TestTrue(*FString::Printf(TEXT("%s says what it's made of in slot %d"), *Mesh->GetName(), Slot), Surface != SurfaceType_Default);
			Seen.Add(Surface);
		}
	}
	TestTrue(*FString::Printf(TEXT("There's something to check (%d)"), Num), Num > 50);
	TestEqual(TEXT("All surfaces are somewhere"), Seen.Num(), 4);
	return true;
}

#endif

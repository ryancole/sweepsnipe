// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/SurfaceMark.h"
#include "Components/DecalComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"

namespace
{
	// How far the decal reaches into the surface and out of it. Bullets hit collision that is plainer than what's drawn, and
	// what's drawn is mostly in front of it: Drydock's dock door by 18 cm. The materials leave out surfaces seen side-on.
	constexpr float MarkDepthInCm = 8.f;
	constexpr float MarkDepthOutCm = 22.f;

	/** Marks are small and seen through a scope, so they only fade out once they're a speck. */
	constexpr float MarkFadeScreenSize = 0.0005f;
}

ASurfaceMark::ASurfaceMark()
{
	PrimaryActorTick.bCanEverTick = false;
	SetReplicates(false);

	Decal = CreateDefaultSubobject<UDecalComponent>(TEXT("Decal"));
	Decal->SetFadeScreenSize(MarkFadeScreenSize);
	SetRootComponent(Decal);
}

ASurfaceMark* ASurfaceMark::PlaceMark(UWorld* World, TSubclassOf<ASurfaceMark> Class, const FVector& Location, const FVector& Normal,
	const FSoftObjectPath& MaterialPath, float SizeCm, int32 MaxMarks)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer || MaxMarks <= 0 || Normal.IsNearlyZero())
	{
		return nullptr;
	}
	UMaterialInterface* Material = Cast<UMaterialInterface>(MaterialPath.TryLoad());
	if (!Material)
	{
		return nullptr;
	}

	TArray<ASurfaceMark*> Marks;
	for (TActorIterator<ASurfaceMark> It(World, Class); It; ++It)
	{
		Marks.Add(*It);
	}
	Marks.Sort([](const ASurfaceMark& A, const ASurfaceMark& B) { return A.Order < B.Order; });
	const uint64 NextOrder = Marks.IsEmpty() ? 0 : Marks.Last()->Order + 1;
	for (int32 Index = 0; Index <= Marks.Num() - MaxMarks; ++Index)
	{
		Marks[Index]->Destroy();
	}

	// Decals project along X. Turned at random, so marks don't all look the same.
	FRotator Rotation = (-Normal).Rotation();
	Rotation.Roll = FMath::FRandRange(-180.f, 180.f);
	const FVector Center = Location + Normal.GetSafeNormal() * (0.5f * (MarkDepthOutCm - MarkDepthInCm));
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	ASurfaceMark* Mark = World->SpawnActor<ASurfaceMark>(Class, FTransform(Rotation, Center), Params);
	if (Mark)
	{
		Mark->Order = NextOrder;
		Mark->Decal->DecalSize = FVector(0.5f * (MarkDepthInCm + MarkDepthOutCm), 0.5f * SizeCm, 0.5f * SizeCm);
		Mark->Decal->SetDecalMaterial(Material);
		Mark->Decal->MarkRenderStateDirty();
	}
	return Mark;
}

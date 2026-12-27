// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/BulletMark.h"
#include "Components/DecalComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Settings/SweepSnipeSettings.h"

namespace
{
	// How far the decal reaches into the surface and out of it. Bullets hit collision that is plainer than what's drawn, and
	// what's drawn is mostly in front of it: Drydock's dock door by 18 cm. The material leaves out surfaces seen side-on.
	constexpr float MarkDepthInCm = 8.f;
	constexpr float MarkDepthOutCm = 22.f;

	/** Marks vary in size by this much either way. */
	constexpr float MarkSizeVariation = 0.15f;

	/** Marks are small and seen through a scope, so they only fade out once they're a speck. */
	constexpr float MarkFadeScreenSize = 0.0005f;
}

ABulletMark::ABulletMark()
{
	PrimaryActorTick.bCanEverTick = false;
	SetReplicates(false);

	Decal = CreateDefaultSubobject<UDecalComponent>(TEXT("Decal"));
	Decal->SetFadeScreenSize(MarkFadeScreenSize);
	SetRootComponent(Decal);
}

void ABulletMark::Place(UWorld* World, const FVector& Location, const FVector& Normal)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	if (!World || World->GetNetMode() == NM_DedicatedServer || Settings.MaxBulletMarks <= 0 || Normal.IsNearlyZero())
	{
		return;
	}
	UMaterialInterface* Material = Cast<UMaterialInterface>(Settings.BulletMarkMaterial.TryLoad());
	if (!Material)
	{
		return;
	}

	TArray<ABulletMark*> Marks;
	for (TActorIterator<ABulletMark> It(World); It; ++It)
	{
		Marks.Add(*It);
	}
	Marks.Sort([](const ABulletMark& A, const ABulletMark& B) { return A.Order < B.Order; });
	const uint64 NextOrder = Marks.IsEmpty() ? 0 : Marks.Last()->Order + 1;
	for (int32 Index = 0; Index <= Marks.Num() - Settings.MaxBulletMarks; ++Index)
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
	if (ABulletMark* Mark = World->SpawnActor<ABulletMark>(StaticClass(), FTransform(Rotation, Center), Params))
	{
		const float HalfSize = 0.5f * Settings.BulletMarkSizeCm * FMath::FRandRange(1.f - MarkSizeVariation, 1.f + MarkSizeVariation);
		Mark->Order = NextOrder;
		Mark->Decal->DecalSize = FVector(0.5f * (MarkDepthInCm + MarkDepthOutCm), HalfSize, HalfSize);
		Mark->Decal->SetDecalMaterial(Material);
		Mark->Decal->MarkRenderStateDirty();
	}
}

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/ParticleEffects.h"
#include "Effects/Surface.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Player/LocalPlayer.h"
#include "Replay/SweepSnipeReplayController.h"
#include "Settings/SweepSnipeSettings.h"

namespace
{
	/** How far a shield stands out from the middle of the body, and up and down from its middle (cm). */
	constexpr double ShieldRadius = 32.0;
	constexpr double ShieldHalfHeight = 85.0;

	UParticleEffectsSubsystem* Get(const UWorld* World)
	{
		return World && !ASweepSnipeReplayController::IsJumping(*World) ? World->GetSubsystem<UParticleEffectsSubsystem>() : nullptr;
	}
}

bool UParticleEffectsSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE) && !IsRunningDedicatedServer();
}

void UParticleEffectsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_DedicatedServer) // As a play-in-editor server is.
	{
		return;
	}
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	TArray<FSoftObjectPath> Paths = { Settings.ShieldHitEffect, Settings.ShieldBreakEffect, Settings.VentSprayEffect };
	for (const TPair<ESurface, FSurfaceImpact>& Impact : Settings.BulletImpacts)
	{
		Paths.Add(Impact.Value.Effect);
		Marks.Add(Cast<UMaterialInterface>(Impact.Value.Mark.TryLoad()));
	}
	for (const FSoftObjectPath& Path : Paths)
	{
		Systems.Add(Cast<UNiagaraSystem>(Path.TryLoad()));
	}
	if (const FPlayableMap* Map = Settings.FindMap(InWorld.GetOutermost()->GetName()))
	{
		for (const FMapEffect& Effect : Map->Effects)
		{
			UNiagaraSystem* System = Cast<UNiagaraSystem>(Effect.Effect.TryLoad());
			for (const FVector& Place : System ? Effect.Places : TArray<FVector>())
			{
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(&InWorld, System, Place);
			}
		}
	}
}

UNiagaraComponent* UParticleEffectsSubsystem::Play(const FSoftObjectPath& Effect, const FVector& Location, FName Parameter, const FVector& Value, USceneComponent* Follow)
{
	UNiagaraSystem* System = GetWorldRef().GetNetMode() == NM_DedicatedServer ? nullptr : Cast<UNiagaraSystem>(Effect.TryLoad());
	if (!System)
	{
		return nullptr;
	}
	// Started once it has its parameter: particles that all start at once would miss it.
	constexpr bool bAutoDestroy = true;
	constexpr bool bAutoActivate = false;
	UNiagaraComponent* Component = Follow
		? UNiagaraFunctionLibrary::SpawnSystemAttached(System, Follow, NAME_None, Location, FRotator::ZeroRotator, EAttachLocation::KeepWorldPosition, bAutoDestroy, bAutoActivate)
		: UNiagaraFunctionLibrary::SpawnSystemAtLocation(&GetWorldRef(), System, Location, FRotator::ZeroRotator, FVector::OneVector, bAutoDestroy, bAutoActivate);
	if (Component)
	{
		if (!Parameter.IsNone())
		{
			Component->SetVariableVec3(Parameter, Value);
		}
		Component->Activate();
		Playing.RemoveAll([](const TWeakObjectPtr<UNiagaraComponent>& Other) { return !Other.IsValid(); });
		Playing.Add(Component);
	}
	return Component;
}

void UParticleEffectsSubsystem::Clear()
{
	for (const TWeakObjectPtr<UNiagaraComponent>& Component : Playing)
	{
		if (Component.IsValid())
		{
			Component->DestroyComponent();
		}
	}
	Playing.Reset();
}

namespace ParticleEffects
{
	void PlayImpact(const UWorld* World, const FVector& Location, const FVector& Normal, ESurface Surface)
	{
		if (UParticleEffectsSubsystem* Effects = Get(World))
		{
			Effects->Play(SweepSnipe::GetBulletImpact(Surface).Effect, Location, TEXT("User.Normal"), Normal);
		}
	}

	FVector FindShield(const FVector& Center, const FVector& Location, FVector& OutNormal)
	{
		const FVector Axis(Center.X, Center.Y, FMath::Clamp(Location.Z, Center.Z - ShieldHalfHeight, Center.Z + ShieldHalfHeight));
		OutNormal = (Location - Axis).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		return Axis + OutNormal * ShieldRadius;
	}

	void PlayShield(const AActor& Who, const FVector& Location, bool bBreaks)
	{
		UParticleEffectsSubsystem* Effects = SweepSnipe::IsFirstPerson(&Who) ? nullptr : Get(Who.GetWorld());
		if (!Effects)
		{
			return;
		}
		const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
		if (bBreaks)
		{
			Effects->Play(Settings.ShieldBreakEffect, Who.GetActorLocation(), NAME_None, FVector::ZeroVector, Who.GetRootComponent());
			return;
		}
		FVector Normal;
		const FVector Place = FindShield(Who.GetActorLocation(), Location, Normal);
		Effects->Play(Settings.ShieldHitEffect, Place, TEXT("User.Normal"), Normal, Who.GetRootComponent());
	}

	void PlayVent(const UWorld* World, const FVector& Location, const FVector& Direction)
	{
		if (UParticleEffectsSubsystem* Effects = Get(World))
		{
			Effects->Play(USweepSnipeSettings::Get().VentSprayEffect, Location, TEXT("User.Direction"), Direction);
		}
	}
}

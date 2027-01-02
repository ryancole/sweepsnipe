// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/SweepSnipeSimSubsystem.h"
#include "Combat/DamageSectionsComponent.h"
#include "Combat/Knock.h"
#include "Combat/VitalsComponent.h"
#include "DrawDebugHelpers.h"
#include "Effects/Corpse.h"
#include "Effects/ShotAudio.h"
#include "Effects/ShotEffects.h"
#include "Effects/Surface.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Settings/SweepSnipeSettings.h"
#include "Weapons/Rocket.h"
#include "Weapons/SniperRifleComponent.h"

using namespace SweepSnipe;
using namespace SweepSnipe::Ballistics;

namespace
{
	int32 GDebugShots = 0;
	FAutoConsoleVariableRef CVarDebugShots(
		TEXT("ss.Debug.Shots"),
		GDebugShots,
		TEXT("Draw each shot: the hitscan sweep surface, the projectile path, ricochets and the sections hit.\n")
		TEXT("Yellow/orange = this client's prediction, green = the server's authoritative result."));

	int32 GDebugSections = 0;
	FAutoConsoleVariableRef CVarDebugSections(
		TEXT("ss.Debug.Sections"),
		GDebugSections,
		TEXT("Draw every target's damage sections (head red, body orange, limbs blue)."));

	FColor SectionColor(EDamageSection Type)
	{
		switch (Type)
		{
		case EDamageSection::Head: return FColor::Red;
		case EDamageSection::Body: return FColor::Orange;
		case EDamageSection::Limb: return FColor(60, 140, 255);
		default: return FColor::White;
		}
	}

	void DrawCapsule(UWorld* World, const FSectionCapsule& Capsule, const FColor& Color, float Duration, float Thickness = 0.f)
	{
#if ENABLE_DRAW_DEBUG
		const FVector Center = 0.5f * (Capsule.A + Capsule.B);
		const FVector Axis = Capsule.B - Capsule.A;
		const float HalfHeight = 0.5f * Axis.Size() + Capsule.Radius;
		const FQuat Rotation = Axis.IsNearlyZero() ? FQuat::Identity : FRotationMatrix::MakeFromZ(Axis).ToQuat();
		DrawDebugCapsule(World, Center, HalfHeight, Capsule.Radius, Rotation, Color, false, Duration, 0, Thickness);
#endif
	}

	/** The real world for a shot: collision traces, live (or rewound) targets, and real damage on the server. */
	class FWorldShotEnvironment final : public IShotEnvironment
	{
	public:
		FWorldShotEnvironment(UWorld* InWorld, const USweepSnipeSimSubsystem& InSim, AActor* InShooter, bool bInAuthoritative, bool bInNoScope = false)
			: World(InWorld)
			, Sim(InSim)
			, Shooter(InShooter)
			, bAuthoritative(bInAuthoritative)
			, bNoScope(bInNoScope)
		{
		}

		void SetTime(double InTime)
		{
			Capsules.Reset();
			Sim.GatherCapsules(InTime, Shooter, Capsules);
		}

		virtual bool TraceWorld(const FVector& From, const FVector& To, FWorldHit& OutHit) override
		{
			FCollisionQueryParams Params(SCENE_QUERY_STAT(SweepSnipeShot), /*bTraceComplex*/ true);
			if (Shooter)
			{
				Params.AddIgnoredActor(Shooter);
			}
			FCollisionObjectQueryParams Objects;
			Objects.AddObjectTypesToQuery(ECC_WorldStatic);
			Objects.AddObjectTypesToQuery(ECC_WorldDynamic);

			FHitResult Hit;
			if (!World->LineTraceSingleByObjectType(Hit, From, To, Objects, Params))
			{
				return false;
			}
			OutHit.Distance = Hit.Distance;
			OutHit.Location = Hit.ImpactPoint;
			OutHit.Normal = Hit.ImpactNormal;
			return true;
		}

		virtual TConstArrayView<FSectionCapsule> GetCapsules() override { return Capsules; }

		virtual FHitOutcome ApplyHit(const FSectionHit& Hit, float DamageScale, const FVector& Direction) override
		{
			FHitOutcome Outcome;
			const UDamageSectionsComponent* Target = Sim.GetTarget(Hit.TargetIndex);
			UVitalsComponent* Vitals = Target ? Target->GetOwner()->FindComponentByClass<UVitalsComponent>() : nullptr;
			if (!Vitals)
			{
				return Outcome;
			}
			if (bAuthoritative)
			{
				const APawn* ShooterPawn = Cast<APawn>(Shooter);
				const int32 Part = Capsules.IsValidIndex(Hit.CapsuleIndex) ? Capsules[Hit.CapsuleIndex].SectionIndex : INDEX_NONE;
				return Vitals->ApplyHit(Hit.Type, DamageScale, ShooterPawn ? ShooterPawn->GetController() : nullptr, Hit.Location, Direction, bNoScope, Part);
			}
			// Prediction: use the replicated shield to guess whether the bullet goes through. Nothing is applied.
			Outcome.ShieldAtImpact = Vitals->GetShield();
			return Outcome;
		}

		TArray<FSectionCapsule> Capsules;

	private:
		UWorld* World;
		const USweepSnipeSimSubsystem& Sim;
		AActor* Shooter;
		bool bAuthoritative;
		bool bNoScope;
	};
}

bool USweepSnipeSimSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId USweepSnipeSimSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USweepSnipeSimSubsystem, STATGROUP_Tickables);
}

float USweepSnipeSimSubsystem::GetTickSeconds() const
{
	return USweepSnipeSettings::Get().SimTickSeconds();
}

bool USweepSnipeSimSubsystem::IsServer() const
{
	return GetWorld()->GetNetMode() != NM_Client;
}

bool USweepSnipeSimSubsystem::IsShotDebugEnabled()
{
	return GDebugShots != 0;
}

void USweepSnipeSimSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	const double Dt = GetTickSeconds();

	if (!bStarted)
	{
		bStarted = true;
		LastFrameTime = Now;
		TickIndex = FMath::FloorToInt64(Now / Dt);
		return;
	}

	OnFrame.Broadcast();

	// Every tick whose time falls in (last frame, this frame] runs now, in order.
	const double FrameSpan = Now - LastFrameTime;
	while ((TickIndex + 1) * Dt <= Now)
	{
		++TickIndex;
		FSweepSnipeSimTick SimTick;
		SimTick.Index = TickIndex;
		SimTick.Time = TickIndex * Dt;
		SimTick.DeltaSeconds = float(Dt);
		SimTick.FrameAlpha = FrameSpan > UE_DOUBLE_SMALL_NUMBER ? float(FMath::Clamp((SimTick.Time - LastFrameTime) / FrameSpan, 0.0, 1.0)) : 1.f;
		StepSimulation(SimTick);
	}
	LastFrameTime = Now;

#if ENABLE_DRAW_DEBUG
	if (GDebugSections && World->GetNetMode() != NM_DedicatedServer)
	{
		TArray<FSectionCapsule> Capsules;
		GatherCapsules(-1.0, nullptr, Capsules);
		for (const FSectionCapsule& Capsule : Capsules)
		{
			DrawCapsule(World, Capsule, SectionColor(Capsule.Type), 0.f);
		}
	}
#endif
}

void USweepSnipeSimSubsystem::StepSimulation(const FSweepSnipeSimTick& SimTick)
{
	// Server: remember where every target was this tick, for rewinding.
	if (IsServer())
	{
		for (const TWeakObjectPtr<UDamageSectionsComponent>& Target : Targets)
		{
			if (UDamageSectionsComponent* Component = Target.Get())
			{
				Component->RecordSnapshot(SimTick.Time);
			}
		}
	}

	// Bullets already in flight move before new shots are fired this tick.
	for (int32 Index = 0; Index < Bullets.Num(); ++Index)
	{
		StepBullet(Bullets[Index], SimTick);
	}
	Bullets.RemoveAll([](const FActiveBullet& Active) { return !Active.Bullet.bAlive; });

	OnSimTick.Broadcast(SimTick);
}

void USweepSnipeSimSubsystem::StepBullet(FActiveBullet& Active, const FSweepSnipeSimTick& SimTick)
{
	FWorldShotEnvironment Env(GetWorld(), *this, Active.Shooter.Get(), Active.bAuthoritative, Active.bNoScope);
	Env.SetTime(Active.bAuthoritative ? SimTick.Time - Active.RewindSeconds : -1.0);

	const int32 FirstPathPoint = FMath::Max(Active.Record.Path.Num() - 1, 0);
	const int32 FirstEvent = Active.Record.Events.Num();
	StepProjectile(Active.Bullet, SimTick.DeltaSeconds, FBallisticsParams::FromSettings(USweepSnipeSettings::Get()), Env, Active.Record);

	if (Active.bAuthoritative)
	{
		const TConstArrayView<FVector> Flown = TConstArrayView<FVector>(Active.Record.Path).RightChop(FirstPathPoint);
		ARocket::ShootDownAlong(*GetWorld(), Flown, nullptr, Active.RewindSeconds);
		Knock::PushAlongPath(*GetWorld(), Flown);
		if (USniperRifleComponent* Rifle = Active.Rifle.Get())
		{
			Rifle->HandleAuthoritativeShotProgress(Active.ShotId, Active.Record, Active.Bullet, FirstPathPoint, FirstEvent, Env.Capsules);
		}
	}
	else
	{
		SpawnTracerSegments(Active.Record, FirstPathPoint, FirstEvent, true, false, Active.Shooter.Get());
		if (IsShotDebugEnabled() && Active.bLocalPrediction)
		{
			DebugDrawRecord(GetWorld(), Active.Record, FirstPathPoint, FirstEvent, FColor::Orange, Env.Capsules);
		}
	}
}

void USweepSnipeSimSubsystem::RegisterTarget(UDamageSectionsComponent* Target)
{
	if (!Target || Targets.Contains(Target))
	{
		return;
	}
	int32 Slot = Targets.IndexOfByPredicate([](const TWeakObjectPtr<UDamageSectionsComponent>& T) { return !T.IsValid(); });
	if (Slot == INDEX_NONE)
	{
		Slot = Targets.Add(Target);
	}
	else
	{
		Targets[Slot] = Target;
	}
	Target->SetTargetIndex(Slot);
}

void USweepSnipeSimSubsystem::UnregisterTarget(UDamageSectionsComponent* Target)
{
	const int32 Slot = Targets.IndexOfByKey(Target);
	if (Slot != INDEX_NONE)
	{
		Targets[Slot] = nullptr;
	}
}

UDamageSectionsComponent* USweepSnipeSimSubsystem::GetTarget(int32 TargetIndex) const
{
	return Targets.IsValidIndex(TargetIndex) ? Targets[TargetIndex].Get() : nullptr;
}

void USweepSnipeSimSubsystem::GatherCapsules(double Time, const AActor* IgnoreActor, TArray<FSectionCapsule>& OutCapsules) const
{
	for (int32 Index = 0; Index < Targets.Num(); ++Index)
	{
		const UDamageSectionsComponent* Target = Targets[Index].Get();
		if (!Target || Target->GetOwner() == IgnoreActor)
		{
			continue;
		}
		if (Time >= 0.0 && IsServer())
		{
			Target->GetCapsulesAtTime(Time, Index, OutCapsules);
		}
		else if (Target->IsHittable())
		{
			Target->GetCurrentCapsules(Index, OutCapsules);
		}
	}
}

double USweepSnipeSimSubsystem::GetRewindSeconds(const APawn& Attacker, double ClientServerTime) const
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const APlayerState* PlayerState = Attacker.GetPlayerState();
	const double HalfRtt = PlayerState ? 0.5 * PlayerState->GetPingInMilliseconds() / 1000.0 : 0.0;
	const double Now = GetWorld()->GetTimeSeconds();
	const double SeenTime = (ClientServerTime > 0.0 ? ClientServerTime : Now) - HalfRtt - Settings.ClientInterpDelaySeconds;
	return FMath::Clamp(Now - SeenTime, 0.0, double(Settings.MaxRewindSeconds));
}

void USweepSnipeSimSubsystem::FireAuthoritativeShot(USniperRifleComponent* Rifle, int32 ShotId, const FSweepSurface& Surface, double RewindSeconds)
{
	check(Rifle);
	AActor* Shooter = Rifle->GetOwner();
	const double ShotTime = TickIndex * double(GetTickSeconds());

	const bool bNoScope = !Rifle->IsScoped(); // Now, not when the bullet gets there.
	FWorldShotEnvironment Env(GetWorld(), *this, Shooter, true, bNoScope);
	Env.SetTime(ShotTime - RewindSeconds);

	FActiveBullet Active;
	Active.Shooter = Shooter;
	Active.Rifle = Rifle;
	Active.ShotId = ShotId;
	Active.RewindSeconds = RewindSeconds;
	Active.bAuthoritative = true;
	Active.bNoScope = bNoScope;
	Active.Bullet = FireHitscan(Surface, FBallisticsParams::FromSettings(USweepSnipeSettings::Get()), Env, Active.Record);

	ARocket::ShootDownAlong(*GetWorld(), Active.Record.Path, &Surface, RewindSeconds);
	Knock::PushAlongPath(*GetWorld(), Active.Record.Path);
	Rifle->RecordShot(Surface, Active.Record, Env.Capsules, RewindSeconds);
	Rifle->HandleAuthoritativeShotProgress(ShotId, Active.Record, Active.Bullet, 0, 0, Env.Capsules);
	if (Active.Bullet.bAlive)
	{
		Bullets.Add(MoveTemp(Active));
	}
}

void USweepSnipeSimSubsystem::FireCosmeticShot(AActor* Shooter, const FSweepSurface& Surface, bool bLocalPrediction)
{
	FWorldShotEnvironment Env(GetWorld(), *this, Shooter, false);
	Env.SetTime(-1.0);

	FActiveBullet Active;
	Active.Shooter = Shooter;
	Active.bLocalPrediction = bLocalPrediction;
	Active.Bullet = FireHitscan(Surface, FBallisticsParams::FromSettings(USweepSnipeSettings::Get()), Env, Active.Record);

	SpawnTracerSegments(Active.Record, 0, 0, true, true, Shooter);
	if (IsShotDebugEnabled() && bLocalPrediction)
	{
		DebugDrawSweep(GetWorld(), Surface, FColor::Yellow);
		DebugDrawRecord(GetWorld(), Active.Record, 0, 0, FColor::Orange, Env.Capsules);
	}
	if (Active.Bullet.bAlive)
	{
		Bullets.Add(MoveTemp(Active));
	}
}

void USweepSnipeSimSubsystem::ContinueCosmeticShot(AActor* Shooter, const FBulletState& Bullet)
{
	if (!Bullet.bAlive)
	{
		return;
	}
	FActiveBullet Active;
	Active.Shooter = Shooter;
	Active.Bullet = Bullet;
	Active.Record.Path.Add(Bullet.Position);
	Bullets.Add(MoveTemp(Active));
}

void USweepSnipeSimSubsystem::SpawnTracerSegments(const FShotRecord& Record, int32 FirstPathPoint, int32 FirstEvent, bool bShowImpacts, bool bFromMuzzle, const AActor* Shooter)
{
	UWorld* World = GetWorld();
	if (World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (Record.Path.IsValidIndex(FirstPathPoint))
	{
		// A new shot starts at the shooter's eye; later progress carries on from the last point.
		const TConstArrayView<FVector> Segment = TConstArrayView<FVector>(Record.Path).RightChop(FirstPathPoint);
		TOptional<FVector> Muzzle;
		if (bFromMuzzle && Segment.Num() > 1)
		{
			Muzzle = ShotEffects::MuzzleLocation(Shooter, Segment[0], Segment[1]);
			ShotEffects::SpawnMuzzleFlash(World, *Muzzle, (Segment[1] - Segment[0]).GetSafeNormal());
		}
		ShotEffects::SpawnTrail(World, Segment, Muzzle);
		ShotAudio::PlayNearMiss(World, Segment, Shooter);
		ACorpse::PushAlongPath(World, Segment);
	}
	if (bShowImpacts)
	{
		for (int32 Index = FirstEvent; Index < Record.Events.Num(); ++Index)
		{
			const FShotEvent& Event = Record.Events[Index];
			if (Event.Type == EShotEventType::WorldImpact || Event.Type == EShotEventType::Ricochet)
			{
				const ESurface Surface = SweepSnipe::FindSurface(*World, Event.Location, Event.Normal);
				ShotEffects::SpawnWorldImpact(World, Event.Location, Event.Normal, Surface);
				ShotAudio::PlayImpact(World, Event.Location, Event.Type == EShotEventType::Ricochet, Surface);
			}
		}
	}
}

void USweepSnipeSimSubsystem::DebugDrawSweep(UWorld* World, const FSweepSurface& Surface, const FColor& Color)
{
#if ENABLE_DRAW_DEBUG
	const float Duration = USweepSnipeSettings::Get().DebugDrawSeconds;
	const float Range = USweepSnipeSettings::Get().HitscanRangeCm();

	// The surface as a fan of triangles between the two tick aims, filled and outlined.
	constexpr int32 Segments = 16;
	TArray<FVector> Vertices;
	TArray<int32> Indices;
	for (int32 Index = 0; Index <= Segments; ++Index)
	{
		const float Alpha = float(Index) / Segments;
		const FVector O = Surface.OriginAt(Alpha);
		Vertices.Add(O);
		Vertices.Add(O + Surface.DirectionAt(Alpha) * Range);
	}
	for (int32 Index = 0; Index < Segments; ++Index)
	{
		const int32 Base = Index * 2;
		Indices.Append({ Base, Base + 1, Base + 3, Base, Base + 3, Base + 2 });
		Indices.Append({ Base, Base + 3, Base + 1, Base, Base + 2, Base + 3 }); // Back faces.
		DrawDebugLine(World, Vertices[Base + 1], Vertices[Base + 3], Color, false, Duration, 0, 2.f);
	}
	DrawDebugMesh(World, Vertices, Indices, FColor(Color.R, Color.G, Color.B, 60), false, Duration);
	DrawDebugLine(World, Surface.Prev.Origin, Surface.Prev.Origin + Surface.Prev.Direction * Range, FColor::Silver, false, Duration, 0, 1.f);
	DrawDebugLine(World, Surface.Cur.Origin, Surface.Cur.Origin + Surface.Cur.Direction * Range, Color, false, Duration, 0, 2.f);
#endif
}

void USweepSnipeSimSubsystem::DebugDrawRecord(UWorld* World, const FShotRecord& Record, int32 FirstPathPoint, int32 FirstEvent, const FColor& PathColor, TConstArrayView<FSectionCapsule> Capsules)
{
#if ENABLE_DRAW_DEBUG
	const float Duration = USweepSnipeSettings::Get().DebugDrawSeconds;
	for (int32 Index = FirstPathPoint; Index + 1 < Record.Path.Num(); ++Index)
	{
		DrawDebugLine(World, Record.Path[Index], Record.Path[Index + 1], PathColor, false, Duration, 0, 3.f);
		DrawDebugPoint(World, Record.Path[Index + 1], 6.f, PathColor, false, Duration);
	}
	for (int32 Index = FirstEvent; Index < Record.Events.Num(); ++Index)
	{
		const FShotEvent& Event = Record.Events[Index];
		switch (Event.Type)
		{
		case EShotEventType::SectionHit:
			DrawDebugSphere(World, Event.Location, 4.f, 8, PathColor, false, Duration, 0, 1.f);
			if (Capsules.IsValidIndex(Event.CapsuleIndex))
			{
				DrawCapsule(World, Capsules[Event.CapsuleIndex], SectionColor(Event.Section), Duration, 1.5f);
			}
			break;
		case EShotEventType::Ricochet:
			DrawDebugSphere(World, Event.Location, 15.f, 12, FColor::Cyan, false, Duration, 0, 2.f);
			DrawDebugDirectionalArrow(World, Event.Location, Event.Location + Event.Normal * 100.f, 20.f, FColor::Cyan, false, Duration, 0, 1.f);
			break;
		case EShotEventType::WorldImpact:
			DrawDebugSphere(World, Event.Location, 8.f, 8, FColor::White, false, Duration);
			break;
		case EShotEventType::Expired:
			DrawDebugPoint(World, Event.Location, 12.f, FColor::Purple, false, Duration);
			break;
		}
	}
#endif
}

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapons/StickyGrenade.h"
#include "Combat/DamageSectionsComponent.h"
#include "Combat/SweepSnipeSimSubsystem.h"
#include "Combat/VitalsComponent.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Effects/Corpse.h"
#include "Effects/PlasmaSmoke.h"
#include "Effects/ShotAudio.h"
#include "Effects/ShotEffects.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Player/LocalPlayer.h"
#include "Settings/SweepSnipeSettings.h"
#include "Weapons/GrenadeComponent.h"

using namespace SweepSnipe;
using namespace SweepSnipe::Ballistics;
using namespace SweepSnipe::Grenades;

DEFINE_LOG_CATEGORY_STATIC(LogStickyGrenade, Log, All);

namespace
{
	/** Of the mesh as modelled. */
	constexpr float MeshRadiusCm = 6.f;
	const FName CoreSlot(TEXT("Core"));

	/** Wisps let out per second, plus one for every so many cm travelled, up to a limit per frame. */
	constexpr float WispsPerSecond = 45.f;
	constexpr float WispSpacingCm = 11.f;
	constexpr float MaxWispsPerFrame = 24.f;

	/** A client holds a grenade against the player it touched for at most this long, waiting for the server. */
	constexpr int32 MaxTicksHeld = 5;

	/** How far up the leg a grenade that was stepped on goes. */
	constexpr float StepAttachLiftCm = 16.f;

	/** Corrections bigger than this snap instead of easing. */
	constexpr float MaxVisualErrorCm = 300.f;
	constexpr float VisualErrorEaseSpeed = 15.f;

	constexpr float GlowIntensity = 2500.f;
	constexpr float GlowRadiusCm = 250.f;
	/** Of the core itself; over 1 blooms. */
	constexpr float CoreBrightness = 4.f;

	/** The exploded grenade lingers, hidden, so every client hears about it. */
	constexpr float ExplodedLingerSeconds = 1.f;
}

AStickyGrenade::AStickyGrenade()
{
	PrimaryActorTick.bCanEverTick = true;
	// Drawn after the bodies it sticks to have moved.
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	bReplicates = true;
	bAlwaysRelevant = true;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->bReceivesDecals = false;
	SetRootComponent(Mesh);

	Smoke = CreateDefaultSubobject<UPlasmaSmokeComponent>(TEXT("Smoke"));
	Smoke->SetupAttachment(Mesh);

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Mesh);
	Glow->SetCastShadows(false);
	Glow->SetIntensity(GlowIntensity);
	Glow->SetAttenuationRadius(GlowRadiusCm);
}

void AStickyGrenade::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AStickyGrenade, State);
}

AStickyGrenade* AStickyGrenade::Throw(UWorld& World, APawn* Thrower, const FVector& Position, const FVector& Velocity)
{
	const FTransform Transform(Position);
	AStickyGrenade* Grenade = World.SpawnActorDeferred<AStickyGrenade>(StaticClass(), Transform, nullptr, Thrower, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Grenade)
	{
		Grenade->ThrowerController = Thrower ? Thrower->GetController() : nullptr;
		Grenade->Body.Position = Position;
		Grenade->Body.Velocity = Velocity;
		Grenade->PrevPosition = Position;
		Grenade->State.Position = Position;
		Grenade->State.Velocity = Velocity;
		Grenade->FinishSpawning(Transform);
	}
	return Grenade;
}

void AStickyGrenade::RemoveAll(UWorld& World)
{
	for (TActorIterator<AStickyGrenade> It(&World); It; ++It)
	{
		It->Destroy();
	}
}

float AStickyGrenade::GetMeshScale()
{
	return USweepSnipeSettings::Get().GrenadeRadiusCm / MeshRadiusCm;
}

bool AStickyGrenade::SweepWorld(const UWorld& World, const FVector& From, const FVector& To, FWorldHit& OutHit)
{
	// The same geometry that stops bullets.
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(SweepSnipeGrenade), /*bTraceComplex*/ true);
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	const FCollisionShape Ball = FCollisionShape::MakeSphere(USweepSnipeSettings::Get().GrenadeRadiusCm);

	FHitResult Hit;
	if (!World.SweepSingleByObjectType(Hit, From, To, FQuat::Identity, Objects, Ball, Params))
	{
		return false;
	}
	OutHit.Distance = Hit.Distance;
	OutHit.Location = Hit.Location;
	OutHit.Normal = Hit.ImpactNormal;
	if (Hit.bStartPenetrating)
	{
		OutHit.Distance = 0.f;
		OutHit.Location = From + Hit.Normal * Hit.PenetrationDepth;
		OutHit.Normal = Hit.Normal;
	}
	return true;
}

bool AStickyGrenade::IsSmokeBetween(const UWorld& World, const FVector& From, const FVector& To)
{
	// The cloud fills the kill radius, but its edge is thin.
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const double Radius = 0.8 * Settings.WuToCm(Settings.GrenadeKillRadiusWU);
	for (TActorIterator<AStickyGrenade> It(&World); It; ++It)
	{
		if (It->State.Phase == EGrenadePhase::Exploded && FMath::PointDistToSegmentSquared(It->Body.Position, From, To) < Radius * Radius)
		{
			return true;
		}
	}
	return false;
}

bool AStickyGrenade::IsLocalPlayer(const AActor* Actor) const
{
	return SweepSnipe::IsLocalHuman(Actor);
}

void AStickyGrenade::BeginPlay()
{
	Super::BeginPlay();

	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	if (USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>())
	{
		TickHandle = Sim->OnSimTick.AddUObject(this, &AStickyGrenade::OnSimTick);
	}

	Mesh->SetStaticMesh(Cast<UStaticMesh>(Settings.GrenadeMesh.TryLoad()));
	Mesh->SetWorldScale3D(FVector(GetMeshScale()));
	Smoke->SetWorldLocation(GetActorLocation());
	Glow->SetLightColor(Settings.GrenadeColor);
	if (GetNetMode() != NM_DedicatedServer)
	{
		CoreMaterial = Mesh->CreateDynamicMaterialInstance(Mesh->GetMaterialIndex(CoreSlot));
		if (CoreMaterial)
		{
			CoreMaterial->SetVectorParameterValue(TEXT("Color"), Settings.GrenadeColor);
		}
		if (!IsLocalPlayer(GetInstigator())) // Who heard it when they pressed the key.
		{
			ShotAudio::PlayAt(GetWorld(), Settings.GrenadeThrowSound, Body.Position);
		}
	}
}

void AStickyGrenade::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>())
	{
		Sim->OnSimTick.Remove(TickHandle);
	}
	if (FuseAudio)
	{
		FuseAudio->Stop();
	}
	Super::EndPlay(EndPlayReason);
}

// ---------------------------------------------------------------------------------------------------------------------
// Simulation

void AStickyGrenade::OnSimTick(const FSweepSnipeSimTick& SimTick)
{
	if (State.Phase == EGrenadePhase::Exploded)
	{
		return;
	}
	LastSimTime = SimTick.Time;
	PrevPosition = Body.Position;

	if (State.Phase == EGrenadePhase::Stuck)
	{
		FVector Position;
		if (ResolveStuckPosition(Position))
		{
			Body.Position = Position;
		}
		if (HasAuthority() && (!StuckSections.IsValid() || !StuckSections->IsHittable()))
		{
			Release();
		}
	}
	else if (State.Phase == EGrenadePhase::Flying)
	{
		StepFlight(SimTick);
	}
	else if (State.Phase == EGrenadePhase::Resting && HasAuthority())
	{
		StickToWhoeverTouches();
	}

	if (!HasAuthority())
	{
		return;
	}
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	if (ThrowTime < 0.0)
	{
		ThrowTime = SimTick.Time;
	}
	// The fuse is lit once and never restarts, even if whoever it's stuck to dies and it falls off. One that never
	// settles, such as after falling off the map, is lit anyway.
	if (ExplodeTime < 0.0 && (State.Phase != EGrenadePhase::Flying || SimTick.Time - ThrowTime >= Settings.GrenadeMaxFlightSeconds))
	{
		ExplodeTime = SimTick.Time + Settings.GrenadeFuseSeconds;
		Publish(State.Phase);
	}
	if (ExplodeTime >= 0.0 && SimTick.Time >= ExplodeTime - UE_KINDA_SMALL_NUMBER)
	{
		Explode();
	}
}

void AStickyGrenade::StepFlight(const FSweepSnipeSimTick& SimTick)
{
	// Players are hit where they are now, not rewound as for bullets: a thrower sees the grenade and its target equally
	// late, so what they see meet, meets.
	TArray<FSectionCapsule> Capsules;
	const USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>();
	if (TicksHeld <= MaxTicksHeld)
	{
		Sim->GatherCapsules(-1.0, GetInstigator(), Capsules);
	}

	const FVector VelocityBefore = Body.Velocity;
	const FStepResult Result = Step(Body, SimTick.DeltaSeconds, FGrenadeParams::FromSettings(USweepSnipeSettings::Get()), Capsules,
		[this](const FVector& From, const FVector& To, FWorldHit& OutHit) { return SweepWorld(*GetWorld(), From, To, OutHit); });

	if (!HasAuthority())
	{
		if (Result.Event == EStepEvent::HitSection)
		{
			// Looks like a stick. Wait for the server to say so; if it doesn't, fly on.
			Body.Velocity = VelocityBefore;
			++TicksHeld;
		}
		return;
	}

	switch (Result.Event)
	{
	case EStepEvent::HitSection:
		Stick(Capsules[Result.CapsuleIndex]);
		break;
	case EStepEvent::Rested:
		Publish(EGrenadePhase::Resting);
		break;
	case EStepEvent::Bounced:
		Publish(EGrenadePhase::Flying);
		break;
	default:
		break;
	}
}

void AStickyGrenade::StickToWhoeverTouches()
{
	const USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>();
	const float Radius = USweepSnipeSettings::Get().GrenadeRadiusCm;
	TArray<FSectionCapsule> Capsules;
	Sim->GatherCapsules(-1.0, nullptr, Capsules);

	// Touching is judged by the body's collision cylinder: feet swing past too fast, and leave too big a gap between
	// them, to be tested on their own. It then goes onto the nearest body part, usually a shin.
	const FSectionCapsule* Nearest = nullptr;
	float NearestDistance = TNumericLimits<float>::Max();
	for (const FSectionCapsule& Capsule : Capsules)
	{
		const AActor* Toucher = Sim->GetTarget(Capsule.TargetIndex)->GetOwner();
		float BodyRadius = 0.f;
		float BodyHalfHeight = 0.f;
		Toucher->GetSimpleCollisionCylinder(BodyRadius, BodyHalfHeight);
		const FVector Offset = Body.Position - Toucher->GetActorLocation();
		const float Distance = DistanceToCapsule(Body.Position, Capsule);
		if (Distance < NearestDistance && Offset.SizeSquared2D() <= FMath::Square(BodyRadius + Radius) && FMath::Abs(Offset.Z) <= BodyHalfHeight + Radius)
		{
			Nearest = &Capsule;
			NearestDistance = Distance;
		}
	}
	if (Nearest)
	{
		// Up at the shin, not under the foot, where a step would push it through the floor.
		Body.Position = AgainstCapsule(Body.Position + FVector(0.0, 0.0, StepAttachLiftCm), Radius, *Nearest);
		Stick(*Nearest);
	}
}

void AStickyGrenade::Stick(const FSectionCapsule& Capsule)
{
	UDamageSectionsComponent* Sections = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>()->GetTarget(Capsule.TargetIndex);
	check(Sections);
	StuckSections = Sections;
	State.Target = Sections->GetOwner();
	State.SectionIndex = uint8(Capsule.SectionIndex);
	State.Offset = Sections->GetSectionTransform(Capsule.SectionIndex).InverseTransformPositionNoScale(Body.Position);
	Body.Velocity = FVector::ZeroVector;
	UE_LOG(LogStickyGrenade, Log, TEXT("%s stuck to %s (section %d)"), *GetName(), *GetNameSafe(State.Target), Capsule.SectionIndex);
	Publish(EGrenadePhase::Stuck);

	if (const AController* Thrower = ThrowerController.Get(); Thrower && Thrower->GetPawn() && Thrower->GetPawn() != State.Target)
	{
		if (UGrenadeComponent* Grenades = Thrower->GetPawn()->FindComponentByClass<UGrenadeComponent>())
		{
			Grenades->ConfirmHit(false);
		}
	}
}

void AStickyGrenade::Release()
{
	const AActor* Target = State.Target;
	Body.Velocity = Target ? Target->GetVelocity() : FVector::ZeroVector;
	StuckSections = nullptr;
	State.Target = nullptr;
	Publish(EGrenadePhase::Flying);
}

bool AStickyGrenade::ResolveStuckPosition(FVector& OutPosition) const
{
	const UDamageSectionsComponent* Sections = State.Target ? State.Target->FindComponentByClass<UDamageSectionsComponent>() : nullptr;
	if (!Sections)
	{
		return false;
	}
	OutPosition = Sections->GetSectionTransform(State.SectionIndex).TransformPositionNoScale(State.Offset);
	// Never lower than their feet: on a leg, a change of pose could carry it through the floor.
	float BodyRadius = 0.f;
	float BodyHalfHeight = 0.f;
	State.Target->GetSimpleCollisionCylinder(BodyRadius, BodyHalfHeight);
	OutPosition.Z = FMath::Max(OutPosition.Z, State.Target->GetActorLocation().Z - BodyHalfHeight + USweepSnipeSettings::Get().GrenadeRadiusCm);
	return true;
}

void AStickyGrenade::Explode()
{
	if (State.Phase == EGrenadePhase::Stuck && State.Target)
	{
		// The body it's on can hold it slightly inside a wall or the floor, which would then shield everyone from it.
		FWorldHit Hit;
		if (SweepWorld(*GetWorld(), State.Target->GetActorLocation(), Body.Position, Hit))
		{
			Body.Position = Hit.Location;
		}
	}
	UE_LOG(LogStickyGrenade, Log, TEXT("%s exploded at %s"), *GetName(), *Body.Position.ToCompactString());
	// Shown first: it shoves the corpses already lying there, and the ones it's about to make get their own push.
	Publish(EGrenadePhase::Exploded);
	DamageTargets();
	SetLifeSpan(FMath::Max(ExplodedLingerSeconds, USweepSnipeSettings::Get().GrenadeSmokeSeconds)); // Bots need to know where the smoke is.
}

void AStickyGrenade::DamageTargets()
{
	struct FVictim
	{
		TWeakObjectPtr<UVitalsComponent> Vitals;
		FBlast Blast;
		FVector Location = FVector::ZeroVector;
		bool bThrower = false;
	};

	const FGrenadeParams Params = FGrenadeParams::FromSettings(USweepSnipeSettings::Get());
	const USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>();
	const APawn* ThrowerPawn = ThrowerController.IsValid() ? ThrowerController->GetPawn() : nullptr;
	const FVector Center = Body.Position;

	// Cover protects: a target only counts through the sections the explosion can see.
	auto IsExposed = [this, &Center](const FVector& Point)
	{
		const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SweepSnipeGrenadeBlast), /*bTraceComplex*/ true);
		FCollisionObjectQueryParams Objects;
		Objects.AddObjectTypesToQuery(ECC_WorldStatic);
		Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
		return !GetWorld()->LineTraceTestByObjectType(Center, Point, Objects, QueryParams);
	};

	TArray<FSectionCapsule> Capsules;
	Sim->GatherCapsules(-1.0, nullptr, Capsules);
	TMap<int32, float> NearestByTarget;
	for (const FSectionCapsule& Capsule : Capsules)
	{
		const float Distance = DistanceToCapsule(Center, Capsule);
		const float* Nearest = NearestByTarget.Find(Capsule.TargetIndex);
		if (Distance < Params.DamageRadius && (!Nearest || Distance < *Nearest) && IsExposed(0.5 * (Capsule.A + Capsule.B)))
		{
			NearestByTarget.Add(Capsule.TargetIndex, Distance);
		}
	}
	// Whoever it's stuck to always dies.
	if (StuckSections.IsValid() && StuckSections->IsHittable())
	{
		NearestByTarget.Add(StuckSections->GetTargetIndex(), 0.f);
	}

	TArray<FVictim> Victims;
	for (const TPair<int32, float>& Pair : NearestByTarget)
	{
		const UDamageSectionsComponent* Sections = Sim->GetTarget(Pair.Key);
		UVitalsComponent* Vitals = Sections ? Sections->GetOwner()->FindComponentByClass<UVitalsComponent>() : nullptr;
		if (!Vitals)
		{
			continue;
		}
		FVictim& Victim = Victims.AddDefaulted_GetRef();
		Victim.Vitals = Vitals;
		Victim.Blast = BlastAt(Pair.Value, Params);
		Victim.Blast.bLethal |= Sections == StuckSections.Get();
		Victim.Location = Sections->GetOwner()->GetActorLocation();
		Victim.bThrower = Sections->GetOwner() == ThrowerPawn;
	}
	// The first death ends a duel's round, so a thrower who takes their opponent with them still scores.
	Victims.StableSort([](const FVictim& A, const FVictim& B) { return !A.bThrower && B.bThrower; });

	bool bHitOther = false;
	bool bKilledOther = false;
	for (const FVictim& Victim : Victims)
	{
		UVitalsComponent* Vitals = Victim.Vitals.Get();
		if (!Vitals || Vitals->IsDead())
		{
			continue;
		}
		const FVector Direction = (Victim.Location - Center).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		const FHitOutcome Outcome = Vitals->ApplyBlast(Victim.Blast.Damage, Victim.Blast.bLethal, ThrowerController.Get(), Center, Direction);
		if (!Victim.bThrower)
		{
			bHitOther = true;
			bKilledOther |= Outcome.bKilled;
		}
	}
	if (bHitOther && ThrowerPawn)
	{
		if (UGrenadeComponent* Grenades = ThrowerPawn->FindComponentByClass<UGrenadeComponent>())
		{
			Grenades->ConfirmHit(bKilledOther);
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// State

void AStickyGrenade::Publish(EGrenadePhase Phase)
{
	State.Phase = Phase;
	State.bFuseLit = ExplodeTime >= 0.0;
	State.Position = Body.Position;
	State.Velocity = Body.Velocity;
	ForceNetUpdate();
	HandleState();
}

void AStickyGrenade::OnRep_State()
{
	Body.Position = State.Position;
	Body.Velocity = State.Velocity;
	if (State.Phase == EGrenadePhase::Stuck)
	{
		ResolveStuckPosition(Body.Position);
	}
	PrevPosition = Body.Position;
	TicksHeld = 0;
	if (bDrawn)
	{
		VisualError = DrawnPosition - Body.Position;
		if (VisualError.SizeSquared() > FMath::Square(MaxVisualErrorCm))
		{
			VisualError = FVector::ZeroVector;
		}
	}
	HandleState();
}

void AStickyGrenade::HandleState()
{
	UWorld* World = GetWorld();
	if (World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const EGrenadePhase Before = ShownPhase;
	ShownPhase = State.Phase;

	if (State.Phase == EGrenadePhase::Exploded)
	{
		if (Before != EGrenadePhase::Exploded)
		{
			SetActorHiddenInGame(true);
			Glow->SetVisibility(false);
			if (FuseAudio)
			{
				FuseAudio->Stop();
			}
			ShotEffects::SpawnExplosion(World, Body.Position, Settings.WuToCm(Settings.GrenadeKillRadiusWU), Settings.GrenadeColor);
			ShotAudio::PlayAt(World, Settings.GrenadeExplosionSound, Body.Position);
			ACorpse::PushFromBlast(World, Body.Position, Settings.WuToCm(Settings.GrenadeDamageRadiusWU));
		}
		return;
	}

	if (State.Phase == EGrenadePhase::Stuck && Before != EGrenadePhase::Stuck)
	{
		// The two players it matters to hear it wherever it is.
		if (IsLocalPlayer(State.Target) || IsLocalPlayer(GetInstigator()))
		{
			ShotAudio::Play2D(World, Settings.GrenadeStickSound);
		}
		else
		{
			ShotAudio::PlayAt(World, Settings.GrenadeStickSound, Body.Position);
		}
	}
	else if (State.Phase == EGrenadePhase::Flying && !State.Velocity.IsZero() && bDrawn && Before == EGrenadePhase::Flying)
	{
		ShotAudio::PlayAt(World, Settings.GrenadeBounceSound, Body.Position);
	}

	if (State.bFuseLit && FuseLitTime < 0.0)
	{
		FuseLitTime = World->GetTimeSeconds();
		FuseAudio = ShotAudio::PlayAttached(Settings.GrenadeFuseSound, Mesh);
	}
}

void AStickyGrenade::EmitWisps(const FVector& From, const FVector& To, float DeltaSeconds)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	WispsDue = FMath::Min(WispsDue + WispsPerSecond * DeltaSeconds + float(FVector::Dist(From, To)) / WispSpacingCm, MaxWispsPerFrame);
	const int32 Count = FMath::FloorToInt32(WispsDue);
	if (Count == 0)
	{
		return;
	}
	WispsDue -= Count;
	FRandomStream Random(FMath::Rand32());
	TArray<PlasmaSmoke::FPuff, TInlineAllocator<24>> Wisps;
	const FVector Origin = Smoke->GetComponentLocation();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector Position = FMath::Lerp(From, To, double(Index + 1) / Count) - Origin;
		Wisps.Add(PlasmaSmoke::MakeWisp(FVector3f(Position), Settings.GrenadeRadiusCm, Settings.GrenadeColor, Smoke->GetClock(), Random));
	}
	Smoke->AddPuffs(Wisps);
}

void AStickyGrenade::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (State.Phase == EGrenadePhase::Exploded)
	{
		return;
	}

	FVector Position = Body.Position;
	if (State.Phase == EGrenadePhase::Stuck)
	{
		ResolveStuckPosition(Position); // Every frame, not just every tick.
	}
	else if (State.Phase == EGrenadePhase::Flying && LastSimTime > 0.0)
	{
		const double Alpha = (GetWorld()->GetTimeSeconds() - LastSimTime) / USweepSnipeSettings::Get().SimTickSeconds();
		Position = FMath::Lerp(PrevPosition, Body.Position, FMath::Clamp(Alpha, 0.0, 1.0));
	}
	VisualError = FMath::VInterpTo(VisualError, FVector::ZeroVector, DeltaSeconds, VisualErrorEaseSpeed);
	const FVector WispsFrom = bDrawn ? DrawnPosition : Position + VisualError;
	DrawnPosition = Position + VisualError;
	bDrawn = true;
	SetActorLocation(DrawnPosition);

	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (!Body.Velocity.IsNearlyZero())
	{
		AddActorLocalRotation(FRotator(-540.f, 200.f, 0.f) * DeltaSeconds); // Tumbles in flight.
	}

	// Stuck to your own head it would fill the view; you still see its light and hear it.
	const TArray<FDamageSectionDef>& Sections = USweepSnipeSettings::Get().DamageSections;
	const bool bOnOwnHead = State.Phase == EGrenadePhase::Stuck && IsLocalPlayer(State.Target)
		&& Sections.IsValidIndex(State.SectionIndex) && Sections[State.SectionIndex].Type == EDamageSection::Head;
	Mesh->SetVisibility(!bOnOwnHead);
	if (!bOnOwnHead)
	{
		EmitWisps(WispsFrom, DrawnPosition, DeltaSeconds);
	}

	// The glow pulses faster as the fuse burns down.
	float Pulse = 1.f;
	if (FuseLitTime >= 0.0)
	{
		const float Burning = float(GetWorld()->GetTimeSeconds() - FuseLitTime);
		Pulse = 1.5f + FMath::Sin(UE_TWO_PI * Burning * (2.f + 1.5f * Burning));
	}
	Glow->SetIntensity(GlowIntensity * Pulse);
	if (CoreMaterial)
	{
		CoreMaterial->SetScalarParameterValue(TEXT("Brightness"), CoreBrightness * Pulse);
	}
}

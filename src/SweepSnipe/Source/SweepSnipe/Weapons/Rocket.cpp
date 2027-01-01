// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapons/Rocket.h"
#include "Combat/Explosion.h"
#include "Combat/VitalsComponent.h"
#include "Combat/Knock.h"
#include "Combat/SweepSnipeSimSubsystem.h"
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
#include "Net/UnrealNetwork.h"
#include "Settings/PlayerSettings.h"
#include "Settings/SweepSnipeSettings.h"
#include "Weapons/RocketLauncherComponent.h"

using namespace SweepSnipe;
using namespace SweepSnipe::Ballistics;
using namespace SweepSnipe::Rockets;

DEFINE_LOG_CATEGORY_STATIC(LogRocket, Log, All);

namespace
{
	/** Half the rocket's length, as something for a bullet to hit. */
	constexpr double HalfLengthCm = 30.0;

	/** A client holds a rocket against what it touched for at most this long, waiting for the server. */
	constexpr int32 MaxTicksHeld = 8;

	/** Between puffs of the full trail; closer together where it's thinner. */
	constexpr float TrailSpacingCm = 45.f;
	/** Next to the shooter's eye a full trail would hide what they're aiming at, so it starts thin and thickens over this distance. */
	constexpr float TrailThickenCm = 1200.f;
	constexpr float TrailStartThickness = 0.2f;
	constexpr int32 MaxPuffsPerFrame = 24;
	/** Behind the middle of the rocket, where its smoke comes out. */
	constexpr double NozzleCm = 27.0;

	/** Corrections bigger than this snap instead of easing. */
	constexpr float MaxVisualErrorCm = 300.f;
	constexpr float VisualErrorEaseSpeed = 5.f;

	constexpr float GlowIntensity = 9000.f;
	constexpr float GlowRadiusCm = 500.f;
	/** Right beside the launcher, all of it would turn that white: it starts at this much, and is all there after this far. */
	constexpr float StartGlow = 0.04f;
	constexpr float FullGlowCm = 400.f;
	const FLinearColor GlowColor(1.f, 0.55f, 0.2f);

	const FRotator TumbleDegreesPerSecond(-420.f, 150.f, 90.f);
}

ARocket::ARocket()
{
	PrimaryActorTick.bCanEverTick = true;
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
	Glow->SetRelativeLocation(FVector(-NozzleCm - 10.0, 0.0, 0.0));
	Glow->SetCastShadows(false);
	Glow->SetIntensity(GlowIntensity * StartGlow);
	Glow->SetAttenuationRadius(GlowRadiusCm);
	Glow->SetLightColor(GlowColor);
}

void ARocket::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ARocket, State);
}

ARocket* ARocket::Launch(UWorld& World, APawn* Shooter, const FVector& Eye, const FVector& Direction)
{
	const FTransform Transform(Direction.Rotation(), Eye);
	ARocket* Rocket = World.SpawnActorDeferred<ARocket>(StaticClass(), Transform, nullptr, Shooter, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Rocket)
	{
		Rocket->ShooterController = Shooter ? Shooter->GetController() : nullptr;
		Rocket->Body.Position = Eye;
		Rocket->Body.Velocity = Direction * FRocketParams::FromSettings(USweepSnipeSettings::Get()).StartSpeed;
		Rocket->State.Position = Rocket->Body.Position;
		Rocket->State.Velocity = Rocket->Body.Velocity;
		Rocket->FinishSpawning(Transform);
	}
	return Rocket;
}

void ARocket::RemoveAll(UWorld& World)
{
	for (TActorIterator<ARocket> It(&World); It; ++It)
	{
		It->Destroy();
	}
}

void ARocket::BeginPlay()
{
	Super::BeginPlay();

	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	if (USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>())
	{
		TickHandle = Sim->OnSimTick.AddUObject(this, &ARocket::OnSimTick);
	}
	Body.Position = State.Position;
	Body.Velocity = State.Velocity;
	Body.bTumbling = State.bTumbling;
	PrevPosition = Body.Position;
	if (GetNetMode() != NM_DedicatedServer && !State.bExploded)
	{
		Mesh->SetStaticMesh(Cast<UStaticMesh>(Settings.RocketMesh.TryLoad()));
		Smoke->SetWorldLocation(Body.Position);
		FlightAudio = ShotAudio::PlayAttached(Settings.RocketFlightSound, Mesh);
		bFlightBinaural = UPlayerSettings::Get().IsBinaural();
		VisualError = URocketLauncherComponent::GetMuzzleLocation(Body.Position, Body.Velocity.GetSafeNormal()) - Body.Position;
		// Now, not at the first tick: a paused replay has none, and the rocket would be drawn round the camera.
		SetActorLocation(Body.Position + VisualError);
	}
}

void ARocket::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>())
	{
		Sim->OnSimTick.Remove(TickHandle);
	}
	if (FlightAudio)
	{
		FlightAudio->Stop();
	}
	Super::EndPlay(EndPlayReason);
}

// ---------------------------------------------------------------------------------------------------------------------
// Simulation

void ARocket::OnSimTick(const FSweepSnipeSimTick& SimTick)
{
	if (State.bExploded)
	{
		return;
	}
	LastSimTime = SimTick.Time;
	PrevPosition = Body.Position;

	// Players are hit where they are now, not rewound as for bullets: a shooter sees the rocket and its target equally
	// late, so what they see meet, meets. It can only come back at its shooter once something has knocked it about.
	TArray<FSectionCapsule> Capsules;
	if (TicksHeld <= MaxTicksHeld)
	{
		GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>()->GatherCapsules(-1.0, Body.bTumbling ? nullptr : GetInstigator(), Capsules);
	}
	const FRocketParams Params = FRocketParams::FromSettings(USweepSnipeSettings::Get());
	const FRocketBody Before = Body;
	const EStepEvent Event = Step(Body, SimTick.DeltaSeconds, Params, Capsules, [this, &Params](const FVector& From, const FVector& To, FWorldHit& OutHit)
	{
		return Explosions::SweepBall(*GetWorld(), From, To, Params.Radius, OutHit);
	});

	if (!HasAuthority())
	{
		if (Event != EStepEvent::None)
		{
			// Looks like the end of it. Wait for the server to say so; if it only seemed to hit someone, it flies on.
			Body.Velocity = Before.Velocity;
			++TicksHeld;
		}
		return;
	}

	const double Oldest = SimTick.Time - USweepSnipeSettings::Get().MaxRewindSeconds - SimTick.DeltaSeconds;
	History.Add({ SimTick.Time, Body.Position });
	while (History.Num() > 2 && History[1].Time <= Oldest)
	{
		History.RemoveAt(0, EAllowShrinking::No);
	}
	if (Event != EStepEvent::None)
	{
		Explode();
	}
}

void ARocket::Explode()
{
	if (State.bExploded)
	{
		return;
	}
	UWorld& World = *GetWorld();
	const FRocketParams Params = FRocketParams::FromSettings(USweepSnipeSettings::Get());
	UE_LOG(LogRocket, Log, TEXT("%s exploded at %s after %.0f m"), *GetName(), *Body.Position.ToCompactString(), Body.DistanceTravelled / 100.f);

	// Shown first: it shoves the corpses already lying there, and the ones it's about to make get their own push.
	State.bExploded = true;
	Publish();
	const Explosions::FResult Result = Explosions::Damage(World, Body.Position, Params.BlastRadius,
		[&Params](float Distance) { return BlastAt(Distance, Params); }, ShooterController.Get(), EWeaponKind::Rocket);
	const APawn* ShooterPawn = ShooterController.IsValid() ? ShooterController->GetPawn() : nullptr;
	URocketLauncherComponent* Launcher = ShooterPawn ? ShooterPawn->FindComponentByClass<URocketLauncherComponent>() : nullptr;
	if (Result.bHitOther && Launcher)
	{
		Launcher->ConfirmHit(Result.bKilledOther);
	}
	KnockAll(World, Body.Position, Params.BlastRadius);
	Knock::PushFromBlast(World, Body.Position, Params.BlastRadius, USweepSnipeSettings::Get().RocketBlastImpulse);
	SetLifeSpan(USweepSnipeSettings::Get().RocketTrailSeconds + 0.5f); // Its trail hangs in the air a while.
}

void ARocket::KnockAll(UWorld& World, const FVector& Center, float Radius)
{
	const FRocketParams Params = FRocketParams::FromSettings(USweepSnipeSettings::Get());
	for (TActorIterator<ARocket> It(&World); It; ++It)
	{
		if (!It->State.bExploded && Rockets::Knock(It->Body, Center, Radius, Params))
		{
			UE_LOG(LogRocket, Log, TEXT("%s knocked off course"), *It->GetName());
			It->Publish();
		}
	}
}

FSectionCapsule ARocket::GetCapsule(double Time) const
{
	FVector Position = Body.Position;
	for (int32 Index = History.Num() - 2; Index >= 0; --Index)
	{
		const FPastPosition& From = History[Index];
		const FPastPosition& To = History[Index + 1];
		if (Time >= From.Time || Index == 0)
		{
			Position = FMath::Lerp(From.Position, To.Position, FMath::Clamp((Time - From.Time) / FMath::Max(To.Time - From.Time, UE_DOUBLE_SMALL_NUMBER), 0.0, 1.0));
			break;
		}
	}
	const FVector Along = Body.Velocity.GetSafeNormal() * HalfLengthCm;
	FSectionCapsule Capsule;
	Capsule.A = Position - Along;
	Capsule.B = Position + Along;
	Capsule.Radius = USweepSnipeSettings::Get().RocketHitRadiusCm;
	Capsule.Type = EDamageSection::Body;
	Capsule.TargetIndex = 0;
	return Capsule;
}

void ARocket::ShootDownAlong(UWorld& World, TConstArrayView<FVector> Path, const FSweepSurface* Sweep, double RewindSeconds)
{
	const USweepSnipeSimSubsystem* Sim = World.GetSubsystem<USweepSnipeSimSubsystem>();
	const double Time = Sim->GetTickIndex() * double(Sim->GetTickSeconds()) - RewindSeconds;
	TArray<ARocket*, TInlineAllocator<4>> Hit;
	for (TActorIterator<ARocket> It(&World); It; ++It)
	{
		if (It->State.bExploded)
		{
			continue;
		}
		const FSectionCapsule Capsule = It->GetCapsule(Time);
		bool bHit = false;
		int32 First = 0;
		if (Sweep && Path.Num() > 1)
		{
			// As a player would be hit: anywhere between the last tick's aim and this one's, if nothing is in the way.
			const TOptional<FSectionHit> Reached = SweepCapsule(*Sweep, Capsule, [&World](const FVector& From, const FVector& To)
			{
				FCollisionObjectQueryParams Objects;
				Objects.AddObjectTypesToQuery(ECC_WorldStatic);
				Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
				return World.LineTraceTestByObjectType(From, To, Objects, FCollisionQueryParams(SCENE_QUERY_STAT(SweepSnipeRocketShot), /*bTraceComplex*/ true));
			});
			bHit = Reached && Reached->Distance <= FVector::Dist(Path[0], Path[1]);
			First = 1;
		}
		for (int32 Index = First; Index + 1 < Path.Num() && !bHit; ++Index)
		{
			const FVector Along = Path[Index + 1] - Path[Index];
			bHit = !ResolveRay(Path[Index], Along.GetSafeNormal(), float(Along.Size()), MakeArrayView(&Capsule, 1)).IsEmpty();
		}
		if (bHit)
		{
			Hit.Add(*It);
		}
	}
	for (ARocket* Rocket : Hit)
	{
		UE_LOG(LogRocket, Log, TEXT("%s shot down"), *Rocket->GetName());
		Rocket->Explode();
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// State

void ARocket::Publish()
{
	State.Position = Body.Position;
	State.Velocity = Body.Velocity;
	State.bTumbling = Body.bTumbling;
	ForceNetUpdate();
	HandleState();
}

void ARocket::OnRep_State()
{
	Body.Position = State.Position;
	Body.Velocity = State.Velocity;
	Body.bTumbling = State.bTumbling;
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

void ARocket::HandleState()
{
	UWorld* World = GetWorld();
	if (World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	Glow->SetVisibility(!State.bTumbling && !State.bExploded);
	if (FlightAudio && (State.bTumbling || State.bExploded)) // The motor is out.
	{
		FlightAudio->FadeOut(0.08f, 0.f);
		FlightAudio = nullptr;
	}
	if (State.bExploded && !bShownExploded)
	{
		bShownExploded = true;
		const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
		const float Radius = Settings.WuToCm(Settings.RocketBlastRadiusWU);
		if (bDrawn && !State.bTumbling)
		{
			EmitTrail(DrawnPosition, Body.Position); // All the way to where it hit.
		}
		Mesh->SetVisibility(false);
		ShotEffects::SpawnExplosion(World, Body.Position, 0.75f * Radius, Settings.RocketSmokeSeconds, Settings.RocketExplosionColor);
		ShotAudio::PlayAt(World, Settings.RocketExplosionSound, Body.Position);
		ACorpse::PushFromBlast(World, Body.Position, Radius);
	}
}

void ARocket::EmitTrail(const FVector& From, const FVector& To)
{
	const float Length = float(FVector::Dist(From, To));
	const FVector Direction = (To - From).GetSafeNormal();
	const FVector Origin = Smoke->GetComponentLocation();
	const float Thickness = FMath::Lerp(TrailStartThickness, 1.f, FMath::Clamp(Body.DistanceTravelled / TrailThickenCm, 0.f, 1.f));
	const float Spacing = TrailSpacingCm * Thickness;
	FRandomStream Random(FMath::Rand32());
	TArray<PlasmaSmoke::FPuff, TInlineAllocator<MaxPuffsPerFrame>> Puffs;
	for (float At = FMath::Max(Spacing - SinceLastPuff, 0.f); At <= Length && Puffs.Num() < MaxPuffsPerFrame; At += Spacing)
	{
		const FVector Position = From + Direction * (At - NozzleCm) - Origin;
		Puffs.Add(PlasmaSmoke::MakeTrailPuff(FVector3f(Position), FVector3f(Direction), USweepSnipeSettings::Get().RocketTrailSeconds, Thickness, Smoke->GetClock(), Random));
	}
	SinceLastPuff = FMath::Fmod(SinceLastPuff + Length, Spacing);
	if (!Puffs.IsEmpty())
	{
		Smoke->AddPuffs(Puffs);
	}
}

void ARocket::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (State.bExploded)
	{
		return;
	}
	if (FlightAudio && bFlightBinaural != UPlayerSettings::Get().IsBinaural())
	{
		bFlightBinaural = !bFlightBinaural;
		FlightAudio->Play();
	}
	FVector Position = Body.Position;
	if (LastSimTime > 0.0)
	{
		const double Alpha = (GetWorld()->GetTimeSeconds() - LastSimTime) / USweepSnipeSettings::Get().SimTickSeconds();
		Position = FMath::Lerp(PrevPosition, Body.Position, FMath::Clamp(Alpha, 0.0, 1.0));
	}
	VisualError = FMath::VInterpTo(VisualError, FVector::ZeroVector, DeltaSeconds, VisualErrorEaseSpeed);
	const FVector TrailFrom = bDrawn ? DrawnPosition : Position + VisualError;
	DrawnPosition = Position + VisualError;
	bDrawn = true;
	if (Body.bTumbling)
	{
		SetActorLocation(DrawnPosition);
		AddActorLocalRotation(TumbleDegreesPerSecond * DeltaSeconds);
		return;
	}
	SetActorLocationAndRotation(DrawnPosition, Body.Velocity.Rotation());
	if (GetNetMode() != NM_DedicatedServer)
	{
		Glow->SetIntensity(GlowIntensity * FMath::Lerp(StartGlow, 1.f, FMath::Square(FMath::Clamp(Body.DistanceTravelled / FullGlowCm, 0.f, 1.f))));
		EmitTrail(TrailFrom, DrawnPosition);
	}
}

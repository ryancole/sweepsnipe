// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/MenuSkirmish.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Combat/BallisticsMath.h"
#include "Combat/VitalsComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Effects/Blood.h"
#include "Effects/Corpse.h"
#include "Effects/PlasmaSmoke.h"
#include "Effects/ShellCasing.h"
#include "Effects/ShotEffects.h"
#include "Effects/ShotTrail.h"
#include "Effects/SurfaceMark.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Player/SweepSnipeCharacter.h"
#include "Settings/SweepSnipeSettings.h"
#include "Weapons/SniperRifleComponent.h"

namespace
{
	/** The rifle mesh's bore, above its origin (see scripts/blender/create_rifle.py). */
	constexpr float BoreHeightCm = 4.5f;

	/** A bullet's length and width (cm): a few times the real size, to be seen. */
	constexpr float BulletLengthCm = 9.f;
	constexpr float BulletWidthCm = 2.2f;

	/** How far a bullet that hits nothing goes. */
	constexpr float BulletRangeCm = 20000.f;

	/** Time slows further, to this fraction, as a bullet passes its target: over this many seconds to either side. */
	constexpr float PassingSlowdown = 0.45f;
	constexpr float PassingSeconds = 0.05f;

	/** The bolt opens this long after a shot. */
	constexpr float CycleDelaySeconds = 0.12f;

	FVector Muzzle(const ASweepSnipeCharacter& Shooter)
	{
		const UStaticMeshComponent* Rifle = Shooter.GetWorldRifle();
		const UStaticMesh* Mesh = Rifle->GetStaticMesh();
		return Rifle->GetComponentTransform().TransformPosition(FVector(Mesh ? Mesh->GetBoundingBox().Max.X : 100.0, 0.0, BoreHeightCm));
	}

	void SpawnPuffs(UWorld& World, const FVector& Location, TConstArrayView<SweepSnipe::PlasmaSmoke::FPuff> Puffs)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (APlasmaSmokeActor* Smoke = World.SpawnActor<APlasmaSmokeActor>(APlasmaSmokeActor::StaticClass(), FTransform(Location), Params))
		{
			Smoke->Setup(Puffs);
		}
	}

	/** The game's own flash is a plain ball that's gone in two frames. Slowed down, it needs to be fire and smoke. */
	void SpawnMuzzleBlast(UWorld& World, const FVector& Location, const FVector& Direction)
	{
		TArray<SweepSnipe::PlasmaSmoke::FPuff> Puffs;
		const FVector3f Along(Direction);
		auto AddPuff = [&Puffs, &Along](float Speed, float Spread) -> SweepSnipe::PlasmaSmoke::FPuff&
		{
			SweepSnipe::PlasmaSmoke::FPuff& Puff = Puffs.AddDefaulted_GetRef();
			Puff.Velocity = (Along + FVector3f(FMath::VRand()) * Spread) * Speed;
			Puff.Angle = FMath::FRandRange(0.f, UE_TWO_PI);
			Puff.Spin = FMath::FRandRange(-2.f, 2.f);
			Puff.Shape = FMath::RandHelper(4);
			return Puff;
		};
		for (int32 Index = 0; Index < 10; ++Index)
		{
			SweepSnipe::PlasmaSmoke::FPuff& Fire = AddPuff(FMath::FRandRange(200.f, 1100.f), 0.12f);
			Fire.Drag = 14.f;
			Fire.Lifetime = FMath::FRandRange(0.04f, 0.09f);
			Fire.StartRadius = 4.f;
			Fire.EndRadius = FMath::FRandRange(8.f, 15.f);
			Fire.StartColor = FLinearColor(1.f, 0.75f, 0.4f);
			Fire.EndColor = FLinearColor(0.9f, 0.25f, 0.04f);
			Fire.Opacity = 0.9f;
		}
		for (int32 Index = 0; Index < 12; ++Index)
		{
			SweepSnipe::PlasmaSmoke::FPuff& Smoke = AddPuff(FMath::FRandRange(80.f, 700.f), 0.35f);
			Smoke.Drag = 7.f;
			Smoke.Rise = 12.f;
			Smoke.Lifetime = FMath::FRandRange(0.4f, 1.2f);
			Smoke.StartRadius = 4.f;
			Smoke.EndRadius = FMath::FRandRange(16.f, 34.f);
			Smoke.StartColor = FLinearColor(0.4f, 0.36f, 0.32f);
			Smoke.EndColor = FLinearColor(0.25f, 0.25f, 0.26f);
			Smoke.Opacity = 0.3f;
		}
		SpawnPuffs(World, Location, Puffs);

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AShotEffectActor* Light = World.SpawnActor<AShotEffectActor>(AShotEffectActor::StaticClass(), FTransform(Location), Params))
		{
			Light->Setup(nullptr, FLinearColor(1.f, 0.6f, 0.25f), 0.09f, false, 6000.f);
		}
	}

	/** Dirt and chips thrown off a wall or the ground. */
	void SpawnDust(UWorld& World, const FVector& Location, const FVector& Normal)
	{
		TArray<SweepSnipe::PlasmaSmoke::FPuff> Puffs;
		for (int32 Index = 0; Index < 16; ++Index)
		{
			SweepSnipe::PlasmaSmoke::FPuff& Puff = Puffs.AddDefaulted_GetRef();
			Puff.Velocity = FVector3f(FMath::VRandCone(Normal, 0.6f)) * FMath::FRandRange(80.f, 600.f);
			Puff.Drag = 5.f;
			Puff.Lifetime = FMath::FRandRange(0.4f, 1.1f);
			Puff.StartRadius = 3.f;
			Puff.EndRadius = FMath::FRandRange(12.f, 35.f);
			Puff.Angle = FMath::FRandRange(0.f, UE_TWO_PI);
			Puff.StartColor = FLinearColor(0.35f, 0.3f, 0.24f);
			Puff.EndColor = FLinearColor(0.25f, 0.23f, 0.2f);
			Puff.Opacity = 0.45f;
			Puff.Shape = FMath::RandHelper(4);
		}
		SpawnPuffs(World, Location, Puffs);
	}
}

AMenuSkirmish::AMenuSkirmish(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
	// After the soldiers' poses, which say where their rifles and heads are.
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	SetReplicates(false);

	UCameraComponent* Lens = GetCameraComponent();
	Lens->SetConstraintAspectRatio(false);
	FPostProcessSettings& Look = Lens->PostProcessSettings;
	// Cold, a little drained and dark, so the menu reads over it.
	Look.bOverride_ColorSaturation = true;
	Look.ColorSaturation = FVector4(0.72, 0.72, 0.72, 1.0);
	Look.bOverride_ColorContrast = true;
	Look.ColorContrast = FVector4(1.08, 1.08, 1.08, 1.0);
	Look.bOverride_ColorGain = true;
	Look.ColorGain = FVector4(0.78, 0.92, 1.12, 1.0);
	Look.bOverride_AutoExposureBias = true;
	Look.AutoExposureBias = 0.45f;
	// Eyes adapt on the world's time, which is slow here.
	Look.bOverride_AutoExposureSpeedUp = Look.bOverride_AutoExposureSpeedDown = true;
	Look.AutoExposureSpeedUp = Look.AutoExposureSpeedDown = 20.f;
	Look.bOverride_VignetteIntensity = true;
	Look.VignetteIntensity = 0.6f;
	Look.bOverride_DepthOfFieldFstop = true;
	Look.DepthOfFieldFstop = 1.8f;
	Look.bOverride_DepthOfFieldFocalDistance = true;
}

void AMenuSkirmish::Start(APlayerController& InViewer)
{
	Viewer = &InViewer;
	BulletMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (Scenes.IsEmpty())
	{
		return;
	}
	InViewer.SetViewTarget(this);
	BeginScene(0);
}

void AMenuSkirmish::ClearScene()
{
	for (ASweepSnipeCharacter* Duelist : Duelists)
	{
		if (Duelist)
		{
			Duelist->Destroy();
		}
	}
	Duelists.Reset();
	for (const FBullet& Bullet : Bullets)
	{
		if (Bullet.Mesh.IsValid())
		{
			Bullet.Mesh->DestroyComponent();
		}
	}
	Bullets.Reset();

	const UClass* Leftovers[] = { ACorpse::StaticClass(), ABloodSpray::StaticClass(), ASurfaceMark::StaticClass(), AShellCasing::StaticClass(),
		AShotTrailActor::StaticClass(), APlasmaSmokeActor::StaticClass(), AShotEffectActor::StaticClass() };
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		for (const UClass* Class : Leftovers)
		{
			if (It->IsA(Class))
			{
				It->Destroy();
				break;
			}
		}
	}
}

void AMenuSkirmish::BeginScene(int32 Index)
{
	ClearScene();
	SceneIndex = Index;
	ShotsFired = 0;
	RealTime = 0.f;
	OpensAt = GetWorld()->GetTimeSeconds() + LeadInSeconds;
	UGameplayStatics::SetGlobalTimeDilation(this, 1.f); // For the lead-in.

	auto FindGround = [this](FVector Feet)
	{
		FHitResult Ground;
		const bool bFound = GetWorld()->LineTraceSingleByObjectType(Ground, Feet + FVector(0.0, 0.0, 150.0), Feet - FVector(0.0, 0.0, 1000.0), FCollisionObjectQueryParams(ECC_WorldStatic));
		return bFound ? FVector(Ground.ImpactPoint) : Feet;
	};
	GroundZ = Scene().Duelists.IsValidIndex(Scene().Focus) ? FindGround(Scene().Duelists[Scene().Focus].Start).Z : 0.0;
	for (const FMenuDuelist& Duelist : Scene().Duelists)
	{
		const ASweepSnipeCharacter* Defaults = GetDefault<ASweepSnipeCharacter>();
		const float RunSpeed = Defaults->GetCharacterMovement()->MaxWalkSpeed;
		const FVector Feet = FindGround(Duelist.Start - Duelist.Run * RunSpeed * LeadInSeconds);
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		const FTransform At(Feet + FVector(0.0, 0.0, Defaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.0));
		ASweepSnipeCharacter* Character = GetWorld()->SpawnActor<ASweepSnipeCharacter>(ASweepSnipeCharacter::StaticClass(), At, Params);
		if (Character)
		{
			Character->GetCharacterMovement()->bRunPhysicsWithNoController = true;
			Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
			if (Duelist.bCrouched)
			{
				Character->Crouch();
			}
		}
		Duelists.Add(Character);
	}
	MoveDuelists();
	MoveCamera(0.f);
	if (Viewer.IsValid() && Viewer->PlayerCameraManager)
	{
		Viewer->PlayerCameraManager->SetManualCameraFade(1.f, FLinearColor::Black, false);
		Viewer->PlayerCameraManager->SetGameCameraCutThisFrame();
	}
}

void AMenuSkirmish::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Viewer.IsValid() || Scenes.IsEmpty())
	{
		return;
	}

	const float Time = float(GetWorld()->GetTimeSeconds() - OpensAt);
	MoveDuelists();
	while (ShotsFired < Scene().Shots.Num() && Time >= Scene().Shots[ShotsFired].FireAt)
	{
		Fire(Scene().Shots[ShotsFired++]);
	}
	MoveBullets();
	MoveCamera(Time);
	if (Time < 0.f)
	{
		return;
	}

	// Slower still while a bullet passes someone.
	float Speed = Scene().Speed;
	for (const FBullet& Bullet : Bullets)
	{
		const float FromTarget = FMath::Abs(float(GetWorld()->GetTimeSeconds() - Bullet.FiredAt) - Bullet.TargetSeconds);
		Speed = FMath::Min(Speed, Scene().Speed * FMath::Lerp(PassingSlowdown, 1.f, FMath::SmoothStep(0.f, PassingSeconds, FromTarget)));
	}
	UGameplayStatics::SetGlobalTimeDilation(this, Speed);

	// The fade is in real time.
	RealTime += FApp::GetDeltaTime();
	const float RealTimeLeft = (Scene().Seconds - Time) / Scene().Speed;
	const float Shown = FMath::Clamp(FMath::Min(RealTime, RealTimeLeft) / FMath::Max(FadeSeconds, 0.01f), 0.f, 1.f);
	if (Viewer->PlayerCameraManager)
	{
		Viewer->PlayerCameraManager->SetManualCameraFade(1.f - FMath::SmoothStep(0.f, 1.f, Shown), FLinearColor::Black, false);
	}
	if (RealTimeLeft <= 0.f)
	{
		BeginScene((SceneIndex + 1) % Scenes.Num());
	}
}

void AMenuSkirmish::MoveDuelists()
{
	const float Time = float(GetWorld()->GetTimeSeconds() - OpensAt);
	for (int32 Index = 0; Index < Duelists.Num(); ++Index)
	{
		ASweepSnipeCharacter* Character = Duelists[Index];
		if (!Character || Character->GetVitals()->IsDead())
		{
			continue;
		}
		const FMenuDuelist& Duelist = Scene().Duelists[Index];
		Character->AddMovementInput(Duelist.Run);
		if (Duelist.JumpAt >= 0.f && Time >= Duelist.JumpAt)
		{
			Character->Jump(); // Once: it has to be let go of before another.
		}

		// They watch whomever they shoot at, or are shot at by.
		const FMenuShot* Shot = Scene().Shots.FindByPredicate([Index](const FMenuShot& Candidate) { return Candidate.Shooter == Index || Candidate.Target == Index; });
		const int32 Other = Shot ? (Shot->Shooter == Index ? Shot->Target : Shot->Shooter) : INDEX_NONE;
		if (Duelists.IsValidIndex(Other) && Duelists[Other] && !Duelists[Other]->GetVitals()->IsDead())
		{
			const FRotator Aim = (Duelists[Other]->GetHeadCenter() - Character->GetPawnViewLocation()).Rotation();
			Character->SetActorRotation(FRotator(0.0, Aim.Yaw, 0.0));
			Character->SetRemoteViewPitch(float(Aim.Pitch));
		}
	}
}

void AMenuSkirmish::Fire(const FMenuShot& Shot)
{
	ASweepSnipeCharacter* Shooter = Duelists.IsValidIndex(Shot.Shooter) ? Duelists[Shot.Shooter] : nullptr;
	ASweepSnipeCharacter* Target = Duelists.IsValidIndex(Shot.Target) ? Duelists[Shot.Target] : nullptr;
	if (!Shooter || !Target || Shooter->GetVitals()->IsDead())
	{
		return;
	}

	// Lead the target.
	const FVector From = Muzzle(*Shooter);
	const float Flight = FMath::Max(Shot.FlightSeconds, 0.01f);
	FVector Aim = Target->GetHeadCenter();
	if (!Target->GetVitals()->IsDead())
	{
		Aim += Target->GetVelocity() * Flight;
		if (Target->GetCharacterMovement()->IsFalling())
		{
			Aim.Z += 0.5 * Target->GetCharacterMovement()->GetGravityZ() * FMath::Square(Flight);
		}
	}
	Aim += (Aim - From).Rotation().RotateVector(Shot.Miss);
	const FVector Direction = (Aim - From).GetSafeNormal();

	FBullet& Bullet = Bullets.AddDefaulted_GetRef();
	Bullet.Target = Target;
	Bullet.From = From;
	Bullet.To = From + Direction * BulletRangeCm;
	Bullet.bHitsTarget = Shot.Miss.IsNearlyZero();
	FHitResult Wall;
	if (GetWorld()->LineTraceSingleByObjectType(Wall, From, Bullet.To, FCollisionObjectQueryParams(ECC_WorldStatic)))
	{
		Bullet.To = Wall.ImpactPoint;
		Bullet.Normal = Wall.ImpactNormal;
		Bullet.bHitsWall = true;
	}
	const float Speed = float(FVector::Dist(From, Aim)) / Flight;
	Bullet.FiredAt = GetWorld()->GetTimeSeconds();
	Bullet.TargetSeconds = Flight;
	Bullet.WallSeconds = float(FVector::Dist(From, Bullet.To)) / Speed;

	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	Mesh->SetStaticMesh(BulletMesh);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetUsingAbsoluteLocation(true);
	Mesh->SetUsingAbsoluteRotation(true);
	Mesh->SetUsingAbsoluteScale(true);
	if (const UStaticMesh* Casing = Cast<UStaticMesh>(USweepSnipeSettings::Get().CasingMesh.TryLoad()))
	{
		Mesh->SetMaterial(0, Casing->GetMaterial(0)); // Brass.
	}
	Mesh->SetWorldTransform(FTransform(Direction.Rotation(), From, FVector(BulletLengthCm, BulletWidthCm, BulletWidthCm) / 100.0)); // The sphere is 100 cm across.
	Mesh->RegisterComponent();
	Bullet.Mesh = Mesh;

	// The game's smoke trail, laid down as slowly as this bullet flies.
	using namespace SweepSnipe::ShotTrail;
	FParams Params = FParams::FromSettings(USweepSnipeSettings::Get());
	Params.EmitSpeedCm = Speed;
	Params.StartSeconds = 0.5f * BulletLengthCm / Speed; // From the bullet's tail, not its middle.
	FRandomStream Random(FMath::Rand32());
	const FVector Path[] = { From, Bullet.To };
	TArray<FTrailPoint> Points = BuildPoints(Path, Params, Random);
	if (!Points.IsEmpty())
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AShotTrailActor* Trail = GetWorld()->SpawnActor<AShotTrailActor>(AShotTrailActor::StaticClass(), FTransform(From), SpawnParams))
		{
			Trail->Setup(MoveTemp(Points), Params, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/SweepSnipe/Effects/M_ShotTrail.M_ShotTrail")));
			Bullet.Trail = Trail;
		}
	}

	SpawnMuzzleBlast(*GetWorld(), From, Direction);
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(Shooter, [Shooter]() { Shooter->GetRifle()->OnActionCycled.Broadcast(); }), CycleDelaySeconds, false);
}

void AMenuSkirmish::MoveBullets()
{
	const double Now = GetWorld()->GetTimeSeconds();
	for (FBullet& Bullet : Bullets)
	{
		const float Age = float(Now - Bullet.FiredAt);
		const FVector Direction = (Bullet.To - Bullet.From).GetSafeNormal();
		if (Bullet.bHitsTarget && Age >= Bullet.TargetSeconds)
		{
			Bullet.bHitsTarget = false;
			ASweepSnipeCharacter* Target = Bullet.Target.Get();
			if (Target && !Target->GetVitals()->IsDead())
			{
				const SweepSnipe::FHitOutcome Outcome = Target->GetVitals()->ApplyHit(EDamageSection::Head, 1.f, nullptr, Target->GetHeadCenter(), Direction);
				if (!SweepSnipe::Ballistics::PassesThrough(Outcome.ShieldAtImpact, 0, USweepSnipeSettings::Get().MaxPenetrations))
				{
					// As in the game, a shield stops the bullet, and its smoke with it.
					if (Bullet.Mesh.IsValid())
					{
						Bullet.Mesh->DestroyComponent();
					}
					if (Bullet.Trail.IsValid())
					{
						const float Flown = float(FVector::Dist(Bullet.From, Bullet.To)) * Bullet.TargetSeconds / FMath::Max(Bullet.WallSeconds, UE_SMALL_NUMBER);
						Bullet.Trail->EndAt(Flown);
					}
					continue;
				}
			}
		}
		if (UStaticMeshComponent* Mesh = Bullet.Mesh.Get())
		{
			Mesh->SetWorldLocation(FMath::Lerp(Bullet.From, Bullet.To, FMath::Min(Age / FMath::Max(Bullet.WallSeconds, UE_SMALL_NUMBER), 1.f)));
			if (Age >= Bullet.WallSeconds)
			{
				Mesh->DestroyComponent();
				if (Bullet.bHitsWall)
				{
					SpawnDust(*GetWorld(), Bullet.To, Bullet.Normal);
				}
			}
		}
	}
}

void AMenuSkirmish::MoveCamera(float Time)
{
	const float Alpha = FMath::Clamp(Time / FMath::Max(Scene().Seconds, 0.01f), 0.f, 1.f);
	const FVector Ground(0.0, 0.0, GroundZ);
	const FVector Location = Ground + FMath::Lerp(Scene().CameraFrom, Scene().CameraTo, Alpha);
	const FVector Look = Ground + FMath::Lerp(Scene().LookFrom, Scene().LookTo, Alpha);
	SetActorLocationAndRotation(Location, (Look - Location).Rotation());
	UCameraComponent* Lens = GetCameraComponent();
	Lens->SetFieldOfView(Scene().FieldOfView);
	const ASweepSnipeCharacter* Focus = Duelists.IsValidIndex(Scene().Focus) ? Duelists[Scene().Focus].Get() : nullptr;
	if (Focus)
	{
		// The dead keep it where they stood.
		Lens->PostProcessSettings.DepthOfFieldFocalDistance = FMath::Max(float((Focus->GetActorLocation() - Location) | GetActorForwardVector()), 50.f);
	}
}

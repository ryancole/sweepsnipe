// Copyright Epic Games, Inc. All Rights Reserved.

#include "Range/SweepSnipeDummy.h"
#include "Combat/DamageSectionsComponent.h"
#include "Combat/VitalsComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Effects/Corpse.h"
#include "Effects/FootstepComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/BodyAnimationComponent.h"
#include "Player/SweepSnipeMovementComponent.h"
#include "Settings/SweepSnipeSettings.h"
#include "TimerManager.h"
#include "Weapons/ScopeDisplayComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeDummy, Log, All);

ASweepSnipeDummy::ASweepSnipeDummy(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<USweepSnipeMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessAI = EAutoPossessAI::Disabled;
	// Sniping reaches far past the default 150 m replication cull distance; every client sees every target.
	bAlwaysRelevant = true;

	GetCapsuleComponent()->InitCapsuleSize(35.f, 90.f);

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bRunPhysicsWithNoController = true;
	Movement->GetNavAgentPropertiesRef().bCanCrouch = true;
	Movement->bOrientRotationToMovement = false;

	USkeletalMeshComponent* Body = GetMesh();
	Body->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -90.f), FRotator(0.f, -90.f, 0.f));
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// Glows on rifle thermal screens.
	Body->SetRenderCustomDepth(true);
	Body->SetCustomDepthStencilValue(UScopeDisplayComponent::ThermalStencilValue);

	CorpsePusher = CreateDefaultSubobject<UCapsuleComponent>(TEXT("CorpsePusher"));
	ACorpse::ConfigurePusher(*GetCapsuleComponent(), *CorpsePusher);

	DamageSections = CreateDefaultSubobject<UDamageSectionsComponent>(TEXT("DamageSections"));
	Vitals = CreateDefaultSubobject<UVitalsComponent>(TEXT("Vitals"));
	BodyAnimation = CreateDefaultSubobject<UBodyAnimationComponent>(TEXT("BodyAnimation"));
	Footsteps = CreateDefaultSubobject<UFootstepComponent>(TEXT("Footsteps"));
}

void ASweepSnipeDummy::BeginPlay()
{
	Super::BeginPlay();

	if (USkeletalMesh* BodyAsset = Cast<USkeletalMesh>(USweepSnipeSettings::Get().CharacterMesh.TryLoad()))
	{
		GetMesh()->SetSkeletalMesh(BodyAsset);
	}
	BodyAnimation->AddMesh(GetMesh());
	DamageSections->SetSourceMesh(GetMesh());
	SpawnTransform = GetActorTransform();

	Vitals->OnDeadChanged.AddUObject(this, &ASweepSnipeDummy::HandleDeadChanged);
	if (HasAuthority())
	{
		Vitals->OnDeath.AddUObject(this, &ASweepSnipeDummy::HandleDeath);
		if (bCrouched)
		{
			Crouch();
		}
	}
}

void ASweepSnipeDummy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!HasAuthority() || !bStrafe || Vitals->IsDead())
	{
		return;
	}

	// Turn around at either end of the strafe line.
	const FVector Right = SpawnTransform.GetRotation().GetRightVector();
	const float Offset = FVector::DotProduct(GetActorLocation() - SpawnTransform.GetLocation(), Right);
	if (Offset > StrafeDistance)
	{
		StrafeDirection = -1.f;
	}
	else if (Offset < -StrafeDistance)
	{
		StrafeDirection = 1.f;
	}
	GetCharacterMovement()->MaxWalkSpeed = StrafeSpeed;
	AddMovementInput(Right, StrafeDirection);
}

void ASweepSnipeDummy::HandleDeadChanged()
{
	const bool bDead = Vitals->IsDead();
	DamageSections->SetHittable(!bDead);
	if (bDead)
	{
		ACorpse::Spawn(*GetMesh(), nullptr, GetVelocity(), Vitals->GetDeathBlow());
	}
	GetMesh()->SetVisibility(!bDead, true);
	GetCapsuleComponent()->SetCollisionEnabled(bDead ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	CorpsePusher->SetCollisionEnabled(bDead ? ECollisionEnabled::NoCollision : ECollisionEnabled::PhysicsOnly);
	// Without collision a falling dummy would drop through the floor while it waits to respawn.
	GetCharacterMovement()->SetMovementMode(bDead ? MOVE_None : MOVE_Walking);
}

void ASweepSnipeDummy::HandleDeath(AController* Killer)
{
	UE_LOG(LogSweepSnipeDummy, Log, TEXT("%s killed by %s"), *GetName(), Killer ? *Killer->GetName() : TEXT("nobody"));
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, this, &ASweepSnipeDummy::Respawn, USweepSnipeSettings::Get().RespawnSeconds, false);
}

void ASweepSnipeDummy::Respawn()
{
	TeleportTo(SpawnTransform.GetLocation(), SpawnTransform.Rotator());
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Vitals->ResetVitals();
}

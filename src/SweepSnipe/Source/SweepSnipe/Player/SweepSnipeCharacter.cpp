// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/SweepSnipeCharacter.h"
#include "Animation/AnimationAsset.h"
#include "AnimationRuntime.h"
#include "Camera/CameraComponent.h"
#include "Combat/DamageSectionsComponent.h"
#include "Combat/VitalsComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Effects/Corpse.h"
#include "Effects/FootstepComponent.h"
#include "Effects/ShellCasing.h"
#include "Effects/ShotAudio.h"
#include "Engine/DemoNetDriver.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputActionValue.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Player/BodyAnimationComponent.h"
#include "Player/BodyMeshComponent.h"
#include "Player/LauncherAnimation.h"
#include "Player/MeleeAnimation.h"
#include "Player/RecoilAnimation.h"
#include "Player/ReloadAnimation.h"
#include "Player/SweepSnipeInput.h"
#include "Player/LocalPlayer.h"
#include "Player/SweepSnipeMovementComponent.h"
#include "Player/SweepSnipePlayerController.h"
#include "Player/ThrowAnimation.h"
#include "Player/ViewArmComponent.h"
#include "Settings/PlayerSettings.h"
#include "Replay/SweepSnipeReplayController.h"
#include "Settings/SweepSnipeSettings.h"
#include "Weapons/GrenadeComponent.h"
#include "Weapons/LauncherPickup.h"
#include "Weapons/LensReflectionComponent.h"
#include "Weapons/MeleeComponent.h"
#include "Weapons/RocketLauncherComponent.h"
#include "Weapons/ScopeDisplayComponent.h"
#include "Weapons/SniperRifleComponent.h"
#include "Weapons/StickyGrenade.h"
#include "Weapons/WeaponSlotsComponent.h"

namespace
{
	/** The hand that holds the rifle's grip. */
	const FName RifleHandBone(TEXT("hand_r"));
	const FName ThrowingHandBone(TEXT("hand_l"));

	/** What the guns on the back and the grenades on the belt move with. */
	const FName BackBone(TEXT("spine_04"));
	const FName BeltBone(TEXT("pelvis"));

	/** For the body to get down to its crouched height, or back up. About as long as the eye takes. */
	constexpr float CrouchSeconds = 0.2f;

	/** For a body to go from standing on its feet to hanging in the air, or back; tucked legs come down in it too. */
	constexpr float AirSeconds = 0.1f;

	/** How quickly another player's rifle follows their aim up and down (higher is faster). */
	constexpr float AimPitchInterpSpeed = 25.f;

	/** Kept clear around the eye: more than the camera's near plane. */
	constexpr float EyeRadiusCm = 12.f;

	/** The helmet's, and a little to spare. */
	constexpr float HeadRadiusCm = 14.f;

	/** Of the core of a grenade in the owner's hand: as bright as one lying on the map, since its fuse isn't lit. */
	constexpr float HeldGrenadeBrightness = 2.5f;

	float GMouseSensitivityOverride = 0.f;
	FAutoConsoleVariableRef CVarMouseSensitivity(
		TEXT("ss.MouseSensitivity"),
		GMouseSensitivityOverride,
		TEXT("Degrees of view rotation per mouse count, for tuning while playing. 0 uses MouseSensitivity from the game settings."));

	void SetupHeldGrenade(UStaticMeshComponent& Grenade)
	{
		const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
		Grenade.SetStaticMesh(Cast<UStaticMesh>(Settings.GrenadeMesh.TryLoad()));
		if (UMaterialInstanceDynamic* Core = Grenade.CreateDynamicMaterialInstance(Grenade.GetMaterialIndex(TEXT("Core"))))
		{
			Core->SetVectorParameterValue(TEXT("Color"), Settings.GrenadeColor);
			Core->SetScalarParameterValue(TEXT("Brightness"), HeldGrenadeBrightness);
		}
	}

	/** From a place on the body in its reference pose to one relative to a bone. */
	FTransform RelativeToBone(const USkeletalMesh* Body, FName Bone, const FTransform& OnBody)
	{
		const int32 Index = Body ? Body->GetRefSkeleton().FindBoneIndex(Bone) : INDEX_NONE;
		return Index != INDEX_NONE ? OnBody.GetRelativeTransform(FAnimationRuntime::GetComponentSpaceTransformRefPose(Body->GetRefSkeleton(), Index)) : OnBody;
	}

	/**
	 * A gun slung across the back on its left side, the grip up by the right shoulder and the muzzle down to the left:
	 * GunMiddle (from its grip) at Middle on the body, Tilt degrees from upright, with the muzzle Lean degrees out.
	 */
	FTransform Slung(const FVector& Middle, const FVector& GunMiddle, float Tilt, float Lean)
	{
		const float Across = FMath::DegreesToRadians(Tilt);
		const float Out = FMath::DegreesToRadians(Lean);
		const FVector Barrel(FMath::Sin(Across) * FMath::Cos(Out), -FMath::Sin(Out), -FMath::Cos(Across) * FMath::Cos(Out));
		const FQuat Rotation = FRotationMatrix::MakeFromXY(Barrel, FVector(0.f, -1.f, 0.f)).ToQuat();
		return FTransform(Rotation, Middle - Rotation.RotateVector(GunMiddle));
	}

	/** Null for the mesh's own colors. */
	void SetTeamColors(USkeletalMeshComponent& Mesh, const FTeamColors* Colors)
	{
		Mesh.EmptyOverrideMaterials(); // Not recolored, as a corpse may still wear them.
		if (!Colors)
		{
			return;
		}
		const TPair<const TCHAR*, FLinearColor> Slots[] = {
			{ TEXT("Plate"), Colors->Plates }, { TEXT("Accent"), Colors->Markings }, { TEXT("Suit"), Colors->Suit }, { TEXT("Glow"), Colors->Lights } };
		for (const TPair<const TCHAR*, FLinearColor>& Slot : Slots)
		{
			const int32 Index = Mesh.GetMaterialIndex(Slot.Key);
			if (UMaterialInstanceDynamic* Material = Index != INDEX_NONE ? Mesh.CreateDynamicMaterialInstance(Index) : nullptr)
			{
				Material->SetVectorParameterValue(TEXT("Color"), Slot.Value);
				Material->SetVectorParameterValue(TEXT("PaintColor"), Colors->Markings);
			}
		}
	}

	void SetupMesh(USkeletalMeshComponent* Mesh, USkeletalMesh* Asset)
	{
		if (Mesh && Asset)
		{
			Mesh->SetSkeletalMesh(Asset);
		}
	}
}

ASweepSnipeCharacter::ASweepSnipeCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UBodyMeshComponent>(ACharacter::MeshComponentName)
		.SetDefaultSubobjectClass<USweepSnipeMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	// Sniping reaches far past the default 150 m replication cull distance; every client sees every player.
	bAlwaysRelevant = true;

	GetCapsuleComponent()->InitCapsuleSize(35.f, 90.f);
	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	BaseEyeHeight = 70.f;
	// 20 cm below the top of the head, as when standing: whatever hides the eyes hides nearly all of the head.
	CrouchedEyeHeight = 55.f;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->GetNavAgentPropertiesRef().bCanCrouch = true;
	Movement->bOrientRotationToMovement = false;

	// The body other players see. It also drives the damage sections, so it animates on the dedicated server too.
	USkeletalMeshComponent* Body = GetMesh();
	Body->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -90.f), FRotator(0.f, -90.f, 0.f));
	Body->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::WorldSpaceRepresentation);
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->bReceivesDecals = false; // Bullet marks on the ground don't paint the feet standing on them.
	// Glows on rifle thermal screens.
	Body->SetRenderCustomDepth(true);
	Body->SetCustomDepthStencilValue(UScopeDisplayComponent::ThermalStencilValue);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0.f, 0.f, BaseEyeHeight));
	Camera->bUsePawnControlRotation = true;
	Camera->SetEnableFirstPersonFieldOfView(true);
	Camera->SetFirstPersonFieldOfView(FirstPersonFieldOfView);
	Camera->SetEnableFirstPersonScale(true);
	Camera->SetFirstPersonScale(0.6f);

	// The owner's own body: follows the world body (crouch offsets included), sits slightly back from the camera.
	OwnerBody = CreateDefaultSubobject<UBodyMeshComponent>(TEXT("OwnerBody"));
	OwnerBody->SetupAttachment(Body);
	OwnerBody->SetOnlyOwnerSee(true);
	OwnerBody->SetCastShadow(false);
	OwnerBody->bReceivesDecals = false;
	OwnerBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OwnerBody->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;

	ViewRifle = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ViewRifle"));
	ViewRifle->SetupAttachment(Camera);
	// The rifle mesh's origin is its grip: held low and to the right, stock toward the shoulder.
	ViewRifle->SetRelativeLocationAndRotation(FVector(58.f, 17.f, -21.f), FRotator(0.f, -2.f, 0.f));
	ViewBolt = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ViewBolt"));
	ViewBolt->SetupAttachment(ViewRifle);
	ViewMagazine = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ViewMagazine"));
	ViewMagazine->SetupAttachment(ViewRifle);
	ViewLauncher = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ViewLauncher"));
	ViewLauncher->SetupAttachment(Camera);
	// Its origin is its grip too, but it rides higher, on the shoulder.
	ViewLauncher->SetRelativeLocationAndRotation(FVector(68.f, 26.f, -39.f), FRotator(1.f, -3.f, 0.f));
	ViewSleeve = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ViewSleeve"));
	ViewTray = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ViewTray"));
	ViewBreechRocket = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ViewBreechRocket"));
	ViewTrayRocket = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ViewTrayRocket"));
	for (UStaticMeshComponent* Piece : { ViewSleeve.Get(), ViewTray.Get(), ViewBreechRocket.Get(), ViewTrayRocket.Get() })
	{
		Piece->SetupAttachment(ViewLauncher);
	}
	ViewGrenade = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ViewGrenade"));
	ViewGrenade->SetupAttachment(Camera);
	for (UStaticMeshComponent* Piece : { ViewRifle.Get(), ViewBolt.Get(), ViewMagazine.Get(), ViewLauncher.Get(), ViewSleeve.Get(), ViewTray.Get(),
		ViewBreechRocket.Get(), ViewTrayRocket.Get(), ViewGrenade.Get() })
	{
		Piece->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
		Piece->SetOnlyOwnerSee(true);
		Piece->SetCastShadow(false);
		Piece->bReceivesDecals = false;
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// Until the first UpdateCamera: the opening frames are drawn from before the camera reaches the eye.
		Piece->SetVisibility(false);
	}

	ViewArms = CreateDefaultSubobject<UViewArmComponent>(TEXT("ViewArms"));
	ViewArms->SetupAttachment(ViewRifle);
	ViewArms->SetVisibility(false);

	WorldRifle = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WorldRifle"));
	WorldRifle->SetupAttachment(Body); // Moved to the hand socket in BeginPlay, once the mesh is set.
	// In hand_r's space: grip in the palm, pointing where the body faces in the rifle idle pose (worked out from
	// MF_Rifle_Idle_ADS's hand transform).
	WorldRifle->SetRelativeLocationAndRotation(FVector(-3.94f, -0.78f, 4.23f), FRotator(-8.97f, 168.66f, 17.92f));
	// All hidden from their owner like the body, but still in their shadow and reflections (OwnerNoSee would drop those too).
	WorldBolt = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WorldBolt"));
	WorldBolt->SetupAttachment(WorldRifle);
	WorldMagazine = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WorldMagazine"));
	WorldMagazine->SetupAttachment(WorldRifle);
	WorldLauncher = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WorldLauncher"));
	WorldLauncher->SetupAttachment(Body); // Moved to the hand in BeginPlay, held as the rifle is.
	WorldLauncher->SetRelativeTransform(WorldRifle->GetRelativeTransform());
	WorldLauncher->SetVisibility(false);
	WorldSleeve = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WorldSleeve"));
	WorldTray = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WorldTray"));
	WorldBreechRocket = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WorldBreechRocket"));
	WorldTrayRocket = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WorldTrayRocket"));
	for (UStaticMeshComponent* Piece : { WorldSleeve.Get(), WorldTray.Get(), WorldBreechRocket.Get(), WorldTrayRocket.Get() })
	{
		Piece->SetupAttachment(WorldLauncher);
		Piece->SetVisibility(false);
	}
	WorldGrenade = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WorldGrenade"));
	WorldGrenade->SetupAttachment(Body); // Moved to the hand in BeginPlay.
	WorldGrenade->SetVisibility(false);
	BackGun = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BackGun"));
	BackGun->SetupAttachment(Body); // Moved to the back in UpdateCarried.
	BackGun->SetVisibility(false);

	// Low, or they would stand above the head when the body leans forward to crouch. The rifle's stock is tipped in toward
	// the shoulder and its barrel away from the legs.
	RifleOnBack = Slung(FVector(0.f, -20.f, 100.f), FVector(37.5f, 0.f, 1.5f), 55.f, 5.f);
	LauncherOnBack = Slung(FVector(0.f, -30.f, 110.f), FVector(10.f, 0.f, 9.f), 55.f, 0.f);
	// One on each hip, with the spoked end out. The left hand throws, so the left one goes first.
	GrenadesOnBelt = {
		FTransform(FRotationMatrix::MakeFromZ(-FVector::ForwardVector).ToQuat(), FVector(-24.5f, 1.f, 101.f)),
		FTransform(FRotationMatrix::MakeFromZ(FVector::ForwardVector).ToQuat(), FVector(24.5f, 1.f, 101.f)),
	};
	for (int32 Index = 0; Index < GrenadesOnBelt.Num(); ++Index)
	{
		UStaticMeshComponent* Grenade = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("BeltGrenade%d"), Index));
		Grenade->SetupAttachment(Body); // Moved to the hips in BeginPlay, as is the owner's.
		Grenade->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::WorldSpaceRepresentation);
		BeltGrenades.Add(Grenade);
		UStaticMeshComponent* OwnerGrenade = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("OwnerBeltGrenade%d"), Index));
		OwnerGrenade->SetupAttachment(OwnerBody);
		OwnerGrenade->SetOnlyOwnerSee(true);
		OwnerGrenade->SetCastShadow(false);
		OwnerBeltGrenades.Add(OwnerGrenade);
		for (UStaticMeshComponent* Piece : { Grenade, OwnerGrenade })
		{
			Piece->bReceivesDecals = false;
			Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Piece->SetVisibility(false);
		}
	}
	for (UStaticMeshComponent* Piece : { WorldRifle.Get(), WorldBolt.Get(), WorldMagazine.Get(), WorldLauncher.Get(), WorldSleeve.Get(), WorldTray.Get(),
		WorldBreechRocket.Get(), WorldTrayRocket.Get(), WorldGrenade.Get(), BackGun.Get() })
	{
		Piece->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::WorldSpaceRepresentation);
		Piece->bReceivesDecals = false;
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	CorpsePusher = CreateDefaultSubobject<UCapsuleComponent>(TEXT("CorpsePusher"));
	ACorpse::ConfigurePusher(*GetCapsuleComponent(), *CorpsePusher);

	DamageSections = CreateDefaultSubobject<UDamageSectionsComponent>(TEXT("DamageSections"));
	Vitals = CreateDefaultSubobject<UVitalsComponent>(TEXT("Vitals"));
	Rifle = CreateDefaultSubobject<USniperRifleComponent>(TEXT("Rifle"));
	Launcher = CreateDefaultSubobject<URocketLauncherComponent>(TEXT("Launcher"));
	WeaponSlots = CreateDefaultSubobject<UWeaponSlotsComponent>(TEXT("WeaponSlots"));
	Grenades = CreateDefaultSubobject<UGrenadeComponent>(TEXT("Grenades"));
	Melee = CreateDefaultSubobject<UMeleeComponent>(TEXT("Melee"));
	BodyAnimation = CreateDefaultSubobject<UBodyAnimationComponent>(TEXT("BodyAnimation"));
	Footsteps = CreateDefaultSubobject<UFootstepComponent>(TEXT("Footsteps"));
	ScopeDisplay = CreateDefaultSubobject<UScopeDisplayComponent>(TEXT("ScopeDisplay"));
	LensReflection = CreateDefaultSubobject<ULensReflectionComponent>(TEXT("LensReflection"));
}

void ASweepSnipeCharacter::BeginPlay()
{
	Super::BeginPlay();

	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	USkeletalMesh* BodyAsset = Cast<USkeletalMesh>(Settings.CharacterMesh.TryLoad());
	SetupMesh(GetMesh(), BodyAsset);
	SetupMesh(OwnerBody, BodyAsset);
	WorldRifleAsset = Cast<UStaticMesh>(Settings.RifleMesh.TryLoad());
	WorldRifle->SetStaticMesh(WorldRifleAsset);

	if (GetNetMode() != NM_DedicatedServer)
	{
		WorldRifleFrameAsset = Cast<UStaticMesh>(Settings.RifleFrameMesh.TryLoad());
		ViewRifle->SetStaticMesh(Cast<UStaticMesh>(Settings.RifleViewFrameMesh.TryLoad()));
		ViewBolt->SetStaticMesh(Cast<UStaticMesh>(Settings.RifleBoltMesh.TryLoad()));
		ViewMagazine->SetStaticMesh(Cast<UStaticMesh>(Settings.RifleMagazineMesh.TryLoad()));
		UStaticMesh* LauncherFrame = Cast<UStaticMesh>(Settings.LauncherFrameMesh.TryLoad());
		UStaticMesh* LauncherSleeve = Cast<UStaticMesh>(Settings.LauncherSleeveMesh.TryLoad());
		UStaticMesh* LauncherTray = Cast<UStaticMesh>(Settings.LauncherTrayMesh.TryLoad());
		UStaticMesh* LauncherRocket = Cast<UStaticMesh>(Settings.LauncherRocketMesh.TryLoad());
		ViewLauncher->SetStaticMesh(LauncherFrame);
		ViewSleeve->SetStaticMesh(LauncherSleeve);
		ViewTray->SetStaticMesh(LauncherTray);
		WorldLauncher->SetStaticMesh(LauncherFrame);
		WorldSleeve->SetStaticMesh(LauncherSleeve);
		WorldTray->SetStaticMesh(LauncherTray);
		for (UStaticMeshComponent* Rocket : { ViewBreechRocket.Get(), ViewTrayRocket.Get(), WorldBreechRocket.Get(), WorldTrayRocket.Get() })
		{
			Rocket->SetStaticMesh(LauncherRocket);
		}
		SetupHeldGrenade(*ViewGrenade);
		SetupHeldGrenade(*WorldGrenade);
		WorldLauncherAsset = Cast<UStaticMesh>(Settings.LauncherMesh.TryLoad());
		for (int32 Index = 0; Index < BeltGrenades.Num(); ++Index)
		{
			FTransform OnHips = RelativeToBone(BodyAsset, BeltBone, GrenadesOnBelt.IsValidIndex(Index) ? GrenadesOnBelt[Index] : FTransform::Identity);
			OnHips.SetScale3D(FVector(AStickyGrenade::GetMeshScale()));
			for (UStaticMeshComponent* Grenade : { BeltGrenades[Index].Get(), OwnerBeltGrenades[Index].Get() })
			{
				SetupHeldGrenade(*Grenade);
				Grenade->AttachToComponent(Grenade->GetAttachParent(), FAttachmentTransformRules::KeepRelativeTransform, BeltBone);
				Grenade->SetRelativeTransform(OnHips);
			}
		}
		CasingAsset = Settings.CasingMesh.TryLoad();
	}

	ViewRifleRest = ViewRifle->GetRelativeTransform();
	ViewLauncherRest = ViewLauncher->GetRelativeTransform();
	ScopeDisplay->Setup(ViewRifle, Camera);
	LensReflection->Setup(ViewRifle, Camera);

	WorldRifle->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepRelativeTransform, RifleHandBone);
	WorldLauncher->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepRelativeTransform, RifleHandBone);
	WorldGrenade->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepRelativeTransform, ThrowingHandBone);
	BackGun->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepRelativeTransform, BackBone);
	BodyMesh = CastChecked<UBodyMeshComponent>(GetMesh());
	OwnerBody->SetLeader(BodyMesh);
	OwnerBody->SetTurnPivot(OwnerBodyBackOffset); // It goes round the view, which it's behind.
	BodyMesh->SetRifle(WorldRifle, RifleHandBone, Cast<UAnimationAsset>(Settings.IdleAnimation.TryLoad()));
	BodyMesh->SetHeldGun(WorldRifle, RifleHoldOffset, true);
	if (GetNetMode() != NM_DedicatedServer)
	{
		ViewArms->Setup(BodyAsset, Cast<UAnimationAsset>(Settings.IdleAnimation.TryLoad()), RifleHandBone, WorldRifle->GetRelativeTransform());
	}

	// Only the hips and legs: the upper body would clip through the camera, and the arms would double the rifle's.
	OwnerBody->SetRelativeLocation(FVector(0.f, -OwnerBodyBackOffset, 0.f)); // Mesh space: -Y is backward.
	for (const FName Bone : OwnerBodyHiddenBones)
	{
		OwnerBody->HideBoneByName(Bone, PBO_None);
	}

	BodyAnimation->AddMesh(GetMesh());
	BodyAnimation->AddMesh(OwnerBody);
	DamageSections->SetSourceMesh(GetMesh());

	for (UGunComponent* Gun : TArray<UGunComponent*>{ Rifle, Launcher })
	{
		Gun->OnReloadStarted.AddUObject(this, &ASweepSnipeCharacter::StartReload);
		Gun->OnReloadInterrupted.AddUObject(this, &ASweepSnipeCharacter::StopReload);
	}
	Launcher->OnShotShown.AddUObject(this, &ASweepSnipeCharacter::ShowLauncherShot);
	Rifle->OnShotShown.AddUObject(this, &ASweepSnipeCharacter::StartRecoil);
	Rifle->OnShotAccepted.AddWeakLambda(this, [this](int32) { StartRecoil(); }); // On the server too: the damage sections follow the arms.
	Rifle->OnActionCycled.AddUObject(this, &ASweepSnipeCharacter::CycleBolt);
	Vitals->OnDeadChanged.AddUObject(this, &ASweepSnipeCharacter::HandleDeadChanged);
	// Only the body others see: a hit doesn't move the player's own view or hands.
	Vitals->OnHurt.AddUObject(BodyMesh.Get(), &UBodyMeshComponent::AddHit);
}

void ASweepSnipeCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();

	ASweepSnipePlayerController* PC = Cast<ASweepSnipePlayerController>(GetController());
	if (!PC || !PC->GetInputConfig())
	{
		return;
	}
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
	{
		// Only once: adding it again on a respawn would ignore keys still held, such as the score screen's, until they're released.
		if (!Subsystem->HasMappingContext(PC->GetInputConfig()->MouseAndKeyboard))
		{
			Subsystem->AddMappingContext(PC->GetInputConfig()->MouseAndKeyboard, 0);
		}
	}
}

void ASweepSnipeCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	const ASweepSnipePlayerController* PC = Cast<ASweepSnipePlayerController>(GetController());
	const USweepSnipeInput* Config = PC ? PC->GetInputConfig() : nullptr;
	if (!Input || !Config)
	{
		return;
	}

	Input->BindAction(Config->Move, ETriggerEvent::Triggered, this, &ASweepSnipeCharacter::OnMove);
	Input->BindAction(Config->Look, ETriggerEvent::Triggered, this, &ASweepSnipeCharacter::OnLook);
	Input->BindAction(Config->Jump, ETriggerEvent::Started, this, &ASweepSnipeCharacter::OnJumpStarted);
	Input->BindAction(Config->Jump, ETriggerEvent::Completed, this, &ASweepSnipeCharacter::OnJumpCompleted);
	Input->BindAction(Config->Crouch, ETriggerEvent::Started, this, &ASweepSnipeCharacter::OnCrouchStarted);
	Input->BindAction(Config->Crouch, ETriggerEvent::Completed, this, &ASweepSnipeCharacter::OnCrouchCompleted);
	Input->BindAction(Config->Fire, ETriggerEvent::Started, this, &ASweepSnipeCharacter::OnFire);
	Input->BindAction(Config->Zoom, ETriggerEvent::Started, this, &ASweepSnipeCharacter::OnZoom);
	Input->BindAction(Config->Reload, ETriggerEvent::Started, this, &ASweepSnipeCharacter::OnReload);
	Input->BindAction(Config->SwitchWeapon, ETriggerEvent::Started, this, &ASweepSnipeCharacter::OnSwitchWeapon);
	Input->BindAction(Config->Grenade, ETriggerEvent::Started, this, &ASweepSnipeCharacter::OnGrenade);
	Input->BindAction(Config->Melee, ETriggerEvent::Started, this, &ASweepSnipeCharacter::OnMelee);
}

void ASweepSnipeCharacter::OnMove(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	const FRotator Yaw(0.f, GetControlRotation().Yaw, 0.f);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), Axis.Y);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), Axis.X);
}

void ASweepSnipeCharacter::OnLook(const FInputActionValue& Value)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	float Sensitivity = GMouseSensitivityOverride > 0.f ? GMouseSensitivityOverride : Settings.MouseSensitivity * UPlayerSettings::Get().GetSensitivity();
	const bool bDead = Vitals->IsDead();
	if (Settings.bScaleSensitivityWithZoom && !bDead)
	{
		Sensitivity /= GetHeldGun()->GetMagnification();
	}
	const FVector2D Axis = Value.Get<FVector2D>();
	if (bDead)
	{
		DeathCamera.Turn(Axis.X * Sensitivity, Axis.Y * Sensitivity);
		return;
	}
	AddControllerYawInput(Axis.X * Sensitivity);
	AddControllerPitchInput(Axis.Y * Sensitivity);
}

void ASweepSnipeCharacter::OnJumpStarted() { Jump(); }
void ASweepSnipeCharacter::OnJumpCompleted() { StopJumping(); }
void ASweepSnipeCharacter::OnCrouchStarted() { Crouch(); }
void ASweepSnipeCharacter::OnCrouchCompleted() { UnCrouch(); }
void ASweepSnipeCharacter::OnFire() { if (!Vitals->IsDead()) { GetHeldGun()->PressTrigger(); } }
void ASweepSnipeCharacter::OnZoom() { if (!Vitals->IsDead()) { GetHeldGun()->CycleZoom(); } }
void ASweepSnipeCharacter::OnReload() { if (!Vitals->IsDead()) { GetHeldGun()->RequestReload(); } }
void ASweepSnipeCharacter::OnGrenade() { Grenades->PressThrow(); }
void ASweepSnipeCharacter::OnMelee() { Melee->PressMelee(); }
void ASweepSnipeCharacter::OnSwitchWeapon() { WeaponSlots->PressSwitch(); }

UGunComponent* ASweepSnipeCharacter::GetHeldGun() const
{
	return WeaponSlots->GetHeld() == EHeldWeapon::Launcher ? static_cast<UGunComponent*>(Launcher) : Rifle;
}

void ASweepSnipeCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetWorld()->IsPlayingReplay())
	{
		RecordedViews.Add(RecordedView);
	}
	// On the server too: the rifle's view origin (GetPawnViewLocation) eases the same way there.
	CrouchEyeOffset = FMath::FInterpTo(CrouchEyeOffset, 0.f, DeltaSeconds, CrouchEyeInterpSpeed);
	UpdateDuck(DeltaSeconds);
	UpdateShownGun(DeltaSeconds);
	UpdateCarried();
	if (SweepSnipe::IsFirstPerson(this))
	{
		UpdateCamera(DeltaSeconds);
	}
	else
	{
		LastZoomIndex = INDEX_NONE;
	}
	UpdateBody(DeltaSeconds);
	UpdateRifle();
	UpdateBodyThrow();
	UpdateBodyMelee();
	UpdateTeamColors();
}

void ASweepSnipeCharacter::UpdateTeamColors()
{
	const ASweepSnipePlayerState* State = GetPlayerState<ASweepSnipePlayerState>();
	if (State) // Without one it's someone who is leaving, or whose state is still on its way.
	{
		ShowTeam(State->GetTeam());
	}
}

void ASweepSnipeCharacter::ShowTeam(int32 Team)
{
	if (Team == ShownTeam || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	ShownTeam = Team;
	const TArray<FTeamColors>& Colors = USweepSnipeSettings::Get().TeamColors;
	for (USkeletalMeshComponent* Part : TArray<USkeletalMeshComponent*>{ GetMesh(), OwnerBody, ViewArms })
	{
		SetTeamColors(*Part, Colors.IsValidIndex(ShownTeam) ? &Colors[ShownTeam] : nullptr);
	}
}

void ASweepSnipeCharacter::UpdateDuck(float DeltaSeconds)
{
	// How far below Top (cm above the feet) something Radius wide has to be, over a point that's inside the capsule or near it.
	const double Feet = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	auto Shortfall = [this, Feet](const FVector& Over, float Top, float Radius)
	{
		const FVector From(Over.X, Over.Y, GetActorLocation().Z);
		const FVector To(Over.X, Over.Y, FMath::Max(Feet + Top - Radius, From.Z));
		FHitResult Ceiling;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(SweepSnipeDuck), false, this);
		const bool bHit = GetWorld()->SweepSingleByObjectType(Ceiling, From, To, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(Radius), Params);
		return bHit && !Ceiling.bStartPenetrating ? float(To.Z - Ceiling.Location.Z) : 0.f; // Starting inside something is a wall, not a ceiling.
	};
	// Down at once, so nothing is ever inside the ceiling; back up gently.
	auto Ease = [this, DeltaSeconds](float& Duck, float Target) { Duck = Target >= Duck ? Target : FMath::FInterpTo(Duck, Target, DeltaSeconds, CrouchEyeInterpSpeed); };

	const float EyeHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + BaseEyeHeight + CrouchEyeOffset;
	Ease(EyeDuck, bIsCrouched ? Shortfall(GetActorLocation(), EyeHeight + EyeRadiusCm, EyeRadiusCm) : 0.f);
	Ease(BodyDuck, bIsCrouched ? Shortfall(BodyMesh->GetHeadCenter(), CrouchedBodyHeight, HeadRadiusCm) : 0.f);
}

FVector ASweepSnipeCharacter::GetHeadCenter() const
{
	return CastChecked<UBodyMeshComponent>(GetMesh())->GetHeadCenter();
}

FVector ASweepSnipeCharacter::GetPawnViewLocation() const
{
	return GetActorLocation() + FVector(0.f, 0.f, BaseEyeHeight + CrouchEyeOffset - EyeDuck);
}

void ASweepSnipeCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	if (Vitals->IsDead() && SweepSnipe::IsFirstPerson(this))
	{
		DeathCamera.Update(*GetWorld(), DeltaTime, OutResult.Location, OutResult.Rotation);
	}
}

void ASweepSnipeCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ASweepSnipeCharacter, RecordedView, COND_ReplayOnly);
}

void ASweepSnipeCharacter::PreReplicationForReplay(IRepChangedPropertyTracker& ChangedPropertyTracker)
{
	Super::PreReplicationForReplay(ChangedPropertyTracker);
	if (const AController* Looking = HasAuthority() ? GetController() : nullptr)
	{
		const FRotator Aim = Looking->GetControlRotation();
		const UDemoNetDriver* Recording = GetWorld()->GetDemoNetDriver();
		RecordedView.Time = Recording ? Recording->GetDemoCurrentTime() : 0.f;
		RecordedView.Eye = GetPawnViewLocation();
		RecordedView.Yaw = FRotator::CompressAxisToShort(Aim.Yaw);
		RecordedView.Pitch = FRotator::CompressAxisToShort(Aim.Pitch);
		SetRemoteViewPitch(Aim.Pitch); // The engine only does it when a client gets this pawn.
	}
}

bool ASweepSnipeCharacter::GetRecordedView(FVector& OutEye, FRotator& OutAim) const
{
	const UDemoNetDriver* Replay = GetWorld()->GetDemoNetDriver();
	return Replay && RecordedViews.At(Replay->GetDemoCurrentTime() - SweepSnipe::Replay::FViewHistory::DelaySeconds, OutEye, OutAim);
}

void ASweepSnipeCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	// Crouching drops the capsule and the eye height at once; start the eye where it was and ease it down.
	const float OldEyeHeight = BaseEyeHeight;
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	if (!GetCharacterMovement()->IsFalling()) // There, see KeepHeadInAir.
	{
		CrouchEyeOffset += OldEyeHeight - BaseEyeHeight + ScaledHalfHeightAdjust;
	}
}

void ASweepSnipeCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	const float OldEyeHeight = BaseEyeHeight;
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	if (!GetCharacterMovement()->IsFalling())
	{
		CrouchEyeOffset += OldEyeHeight - BaseEyeHeight - ScaledHalfHeightAdjust;
	}
}

void ASweepSnipeCharacter::KeepHeadInAir(double EyeBefore, double FeetRise)
{
	CrouchEyeOffset += EyeBefore - GetPawnViewLocation().Z;

	// The body is as much lower over its feet as they have come up.
	const double Full = GetStandingHeight() - CrouchedBodyHeight;
	const double Lowered = FMath::Clamp(FMath::SmoothStep(0.0, 1.0, double(CrouchAlpha)) + FeetRise / Full, 0.0, 1.0);
	CrouchAlpha = 0.5 - FMath::Sin(FMath::Asin(1.0 - 2.0 * Lowered) / 3.0); // SmoothStep, backward.

	// Now, as Tick may already have been this frame: neither the view nor the head may jump for one.
	PoseBodyHeight();
	if (!SweepSnipe::IsWatched(this))
	{
		Camera->SetRelativeLocation(FVector(0.f, 0.f, BaseEyeHeight + CrouchEyeOffset - EyeDuck));
	}
}

void ASweepSnipeCharacter::PoseBodyHeight()
{
	if (!BodyMesh)
	{
		return; // Someone already crouched in the air when this client joined: the next Tick does it.
	}
	const float StandingHeight = GetStandingHeight();
	const float MaxHeight = FMath::Lerp(StandingHeight, CrouchedBodyHeight - BodyDuck, FMath::SmoothStep(0.f, 1.f, CrouchAlpha));
	BodyMesh->SetMaxHeight(CrouchAlpha > 0.f ? MaxHeight : 0.f);
	BodyMesh->SetAir(FMath::SmoothStep(0.f, 1.f, AirAlpha), StandingHeight - MaxHeight, FMath::SmoothStep(0.f, 1.f, TuckAlpha));
}

float ASweepSnipeCharacter::GetStandingHeight() const
{
	return 2.f * GetDefault<ASweepSnipeCharacter>(GetClass())->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
}

void ASweepSnipeCharacter::UpdateCamera(float DeltaSeconds)
{
	// The camera sits exactly at the view origin the rifle fires from.
	Camera->SetRelativeLocation(FVector(0.f, 0.f, BaseEyeHeight + CrouchEyeOffset - EyeDuck));
	FVector Eye;
	FRotator Aim;
	if (SweepSnipe::IsWatched(this) && GetRecordedView(Eye, Aim))
	{
		Camera->SetWorldLocationAndRotation(Eye, Aim);
		// The body is where the engine has it, a little ahead: the legs would run off from under the view.
		OwnerBody->SetRelativeLocation(FVector(0.f, -OwnerBodyBackOffset, 0.f));
		OwnerBody->AddWorldOffset(FVector(Eye.X - GetActorLocation().X, Eye.Y - GetActorLocation().Y, 0.0));
		if (const int32 Zoom = GetHeldGun()->GetZoomIndex(); LastZoomIndex != INDEX_NONE && Zoom != LastZoomIndex)
		{
			const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
			ShotAudio::Play2D(GetWorld(), Zoom > 0 ? Settings.ZoomInSound : Settings.ZoomOutSound);
		}
	}
	LastZoomIndex = GetHeldGun()->GetZoomIndex();

	// Dying drops you out of the scope.
	const bool bDead = Vitals->IsDead();
	const float TargetFov = bDead ? USweepSnipeSettings::Get().BaseFieldOfView : GetHeldGun()->GetFieldOfView();
	const float Blend = ZoomBlendSeconds > 0.f ? FMath::Clamp(DeltaSeconds / ZoomBlendSeconds, 0.f, 1.f) : 1.f;
	Camera->SetFieldOfView(FMath::Lerp(Camera->FieldOfView, TargetFov, Blend));
	// The arms are on whichever is shown.
	const bool bShown = !bDead && !GetHeldGun()->IsScoped();
	ViewRifle->SetVisibility(bShown && !bLauncherShown, true);
	ViewLauncher->SetVisibility(bShown && bLauncherShown, true);
}

void ASweepSnipeCharacter::UpdateBody(float DeltaSeconds)
{
	// On the server too: the damage sections follow the body. The crouched walk is too tall by itself.
	CrouchAlpha = FMath::FInterpConstantTo(CrouchAlpha, bIsCrouched ? 1.f : 0.f, DeltaSeconds, 1.f / CrouchSeconds);

	const bool bInAir = GetCharacterMovement()->IsFalling();
	AirAlpha = FMath::FInterpConstantTo(AirAlpha, bInAir ? 1.f : 0.f, DeltaSeconds, 1.f / AirSeconds);
	TuckAlpha = FMath::FInterpConstantTo(TuckAlpha, bInAir && bIsCrouched ? 1.f : 0.f, DeltaSeconds, 1.f / (bInAir ? CrouchSeconds : AirSeconds));
	PoseBodyHeight();

	// The owner and the server have the controller. Everyone else gets the pitch now and then, so ease between.
	if (const AController* Looking = GetController())
	{
		AimPitch = FRotator::NormalizeAxis(Looking->GetControlRotation().Pitch);
	}
	else
	{
		const float Replicated = FRotator::NormalizeAxis(FRotator::DecompressAxisFromShort(GetRemoteViewPitch()));
		AimPitch = FMath::FInterpTo(AimPitch, Replicated, DeltaSeconds, AimPitchInterpSpeed);
	}
	BodyMesh->SetAimPitch(AimPitch);
}

void ASweepSnipeCharacter::StartReload()
{
	const UGunComponent* Gun = GetHeldGun();
	// After a jump in a replay it's already some way through, and what it sounded like is past.
	const float Since = ASweepSnipeReplayController::GetSecondsBefore(*GetWorld(), Gun->GetReloadRecordedTime());
	ReloadStartTime = GetWorld()->GetTimeSeconds() - Since;
	ReloadFromRockets = Launcher->GetMagazineAmmo();
	ReloadToRockets = Launcher->GetRocketsAfterReload();
	LastReloadFraction = FMath::Min(Since / FMath::Max(Gun->GetStats().ReloadSeconds, 0.01f), 1.f);
	if (!SweepSnipe::IsLocalHuman(this)) // The owner hears theirs 2D.
	{
		ReloadAudio = ShotAudio::PlayAttached(Gun->GetStats().ReloadSound, bLauncherShown ? WorldLauncher : WorldRifle);
	}
}

void ASweepSnipeCharacter::StopReload()
{
	ReloadStartTime.Reset();
	if (ReloadAudio.IsValid())
	{
		ReloadAudio->FadeOut(0.05f, 0.f);
	}
}

void ASweepSnipeCharacter::CycleBolt()
{
	BoltCycleStartTime = GetWorld()->GetTimeSeconds();
	EjectCasing();
}

void ASweepSnipeCharacter::StartRecoil()
{
	RecoilStartTime = GetWorld()->GetTimeSeconds();
}

void ASweepSnipeCharacter::ShowLauncherShot()
{
	BoltCycleStartTime = GetWorld()->GetTimeSeconds();
	LastShotSeconds = 0.f;
}

void ASweepSnipeCharacter::UpdateShownGun(float DeltaSeconds)
{
	const bool bShowLauncher = WeaponSlots->GetShown() == EHeldWeapon::Launcher;
	if (bShowLauncher != bLauncherShown)
	{
		bLauncherShown = bShowLauncher;
		BoltCycleStartTime = -1.0;
		RecoilStartTime = -1.0;
		SplitWorldRifle(false);
		// Both are held alike but for the left hand, so the arms move from one to the other.
		ViewArms->AttachToComponent(bLauncherShown ? ViewLauncher : ViewRifle, FAttachmentTransformRules::KeepRelativeTransform);
		ViewArms->SetForeEndGrip(!bLauncherShown);
		BodyMesh->SetHeldGun(bLauncherShown ? WorldLauncher : WorldRifle, bLauncherShown ? LauncherHoldOffset : RifleHoldOffset, !bLauncherShown);
	}
	const bool bDead = Vitals->IsDead();
	WorldRifle->SetVisibility(!bDead && !bLauncherShown, true);
	WorldLauncher->SetVisibility(!bDead && bLauncherShown, true);

	// On the server too: the damage sections follow the arms.
	const SweepSnipe::LauncherAnimation::FSwitchPose Switch = SweepSnipe::LauncherAnimation::EvaluateSwitch(WeaponSlots->GetSwitchFraction());
	BodyMesh->SetSwitch(Switch.Offset, Switch.Turn);

	// The launcher is only ever held at the shoulder.
	const bool bRaised = bLauncherShown || bShowAiming || Rifle->IsScoped();
	RaiseAlpha = FMath::FInterpConstantTo(RaiseAlpha, bRaised ? 1.f : 0.f, DeltaSeconds, 1.f / RaiseSeconds);
	const float Carried = 1.f - FMath::SmoothStep(0.f, 1.f, RaiseAlpha);
	BodyMesh->SetCarry(RifleCarryOffset * Carried, Carried);
}

void ASweepSnipeCharacter::UpdateCarried()
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return; // Only for show: shots don't hit them.
	}
	const bool bDead = Vitals->IsDead();
	UStaticMesh* OnBack = bLauncherShown ? WorldRifleAsset.Get() : Launcher->IsCarried() ? WorldLauncherAsset.Get() : nullptr;
	if (OnBack && OnBack != BackGun->GetStaticMesh())
	{
		BackGun->SetStaticMesh(OnBack);
		BackGun->SetRelativeTransform(RelativeToBone(GetMesh()->GetSkeletalMeshAsset(), BackBone, bLauncherShown ? RifleOnBack : LauncherOnBack));
	}
	BackGun->SetVisibility(!bDead && OnBack);

	const int32 OnBelt = bDead ? 0 : Grenades->GetCountOnBelt();
	for (int32 Index = 0; Index < BeltGrenades.Num(); ++Index)
	{
		BeltGrenades[Index]->SetVisibility(Index < OnBelt);
		OwnerBeltGrenades[Index]->SetVisibility(Index < OnBelt);
	}
}

float ASweepSnipeCharacter::GetShownReload() const
{
	const float Seconds = GetHeldGun()->GetStats().ReloadSeconds;
	return !ReloadStartTime ? 0.f : Seconds > 0.f ? FMath::Min(float(GetWorld()->GetTimeSeconds() - *ReloadStartTime) / Seconds, 1.f) : 1.f;
}

void ASweepSnipeCharacter::UpdateRifle()
{
	using namespace SweepSnipe;
	float Fraction = GetShownReload();
	if (Fraction >= 1.f || Vitals->IsDead())
	{
		ReloadStartTime.Reset();
		Fraction = 0.f;
	}
	FVector BodyOffset = FVector::ZeroVector;
	ReloadAnimation::FPose Pose = bLauncherShown ? UpdateLauncher(Fraction, BodyOffset) : ReloadAnimation::Evaluate(Fraction);
	const bool bReloading = ReloadStartTime.IsSet();
	if (bReloading)
	{
		ReloadAnimation::FPose OnBody = Pose;
		OnBody.RifleOffset += BodyOffset;
		BodyMesh->SetReload(OnBody);
		if (!bLauncherShown)
		{
			BoltCycleStartTime = -1.0; // The hand has the bolt.
		}
	}
	else
	{
		BodyMesh->ClearReload();
	}

	if (BoltCycleStartTime >= 0.0 && !bLauncherShown)
	{
		const float Seconds = float(GetWorld()->GetTimeSeconds() - BoltCycleStartTime);
		if (Seconds < ReloadAnimation::ShotCycleSeconds && !Vitals->IsDead())
		{
			Pose = ReloadAnimation::EvaluateShotCycle(Seconds);
		}
		else
		{
			BoltCycleStartTime = -1.0;
		}
	}
	if (!bLauncherShown)
	{
		SplitWorldRifle(bReloading || BoltCycleStartTime >= 0.0);
		WorldBolt->SetRelativeTransform(Pose.Bolt);
		WorldMagazine->SetRelativeTransform(Pose.Magazine);
	}

	const float SinceShot = RecoilStartTime >= 0.0 ? float(GetWorld()->GetTimeSeconds() - RecoilStartTime) : 0.f;
	if (SinceShot >= RecoilAnimation::RecoilSeconds || Vitals->IsDead())
	{
		RecoilStartTime = -1.0;
	}
	const float RecoilTime = RecoilStartTime >= 0.0 ? SinceShot : 0.f;
	BodyMesh->SetRecoil(RecoilAnimation::EvaluateBody(RecoilTime));
	if (SweepSnipe::IsFirstPerson(this))
	{
		UpdateViewRifle(Pose, RecoilAnimation::Evaluate(RecoilTime));
	}
}

SweepSnipe::ReloadAnimation::FPose ASweepSnipeCharacter::UpdateLauncher(float ReloadFraction, FVector& OutBodyOffset)
{
	using namespace SweepSnipe;
	using namespace SweepSnipe::LauncherAnimation;
	auto PlayCues = [this](TConstArrayView<FCue> Cues, float After, float Until)
	{
		const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
		for (const FCue& Cue : Cues)
		{
			if (Cue.Time <= After || Cue.Time > Until)
			{
				continue;
			}
			const FSoftObjectPath& Sound = Cue.Cue == ECue::Load ? Settings.LauncherLoadSound : Settings.LauncherFeedSound;
			if (IsFirstPerson(this))
			{
				ShotAudio::Play2D(GetWorld(), Sound);
			}
			else
			{
				ShotAudio::PlayAttached(Sound, WorldLauncher);
			}
		}
	};

	LauncherAnimation::FPose Pose;
	if (ReloadFraction > 0.f)
	{
		Pose = EvaluateReload(ReloadFraction, ReloadFromRockets, ReloadToRockets);
		PlayCues(GetReloadCues(ReloadFromRockets, ReloadToRockets), LastReloadFraction, ReloadFraction);
		LastReloadFraction = ReloadFraction;
	}
	else
	{
		// The rockets just loaded only count once the server says so, but they're in there.
		Pose = EvaluateRest(!ReloadStartTime && LastReloadFraction > 0.f && Launcher->IsReloading() ? ReloadToRockets : Launcher->GetMagazineAmmo());
	}

	const float Seconds = BoltCycleStartTime >= 0.0 ? float(GetWorld()->GetTimeSeconds() - BoltCycleStartTime) : ShotSeconds;
	if (Seconds < ShotSeconds && !Vitals->IsDead())
	{
		// Others may hear of the shot before the count.
		const int32 Left = FMath::Min(Launcher->GetMagazineAmmo(), 1);
		const LauncherAnimation::FPose Shot = EvaluateShot(Seconds, Left);
		PlayCues(GetShotCues(Left), LastShotSeconds, Seconds);
		LastShotSeconds = Seconds;
		if (ReloadFraction > 0.f) // Asked for as the next rocket was still feeding: that goes on, before the hand is back with another.
		{
			Pose.Sleeve = Shot.Sleeve;
			Pose.Tray = Shot.Tray;
			Pose.BreechRocket = Shot.BreechRocket;
			Pose.Held.RifleOffset += Shot.Held.RifleOffset;
			Pose.Held.RifleTurn += Shot.Held.RifleTurn;
		}
		else
		{
			Pose = Shot;
		}
	}
	else
	{
		BoltCycleStartTime = -1.0;
	}

	const auto Place = [&Pose](UStaticMeshComponent& Sleeve, UStaticMeshComponent& Tray, UStaticMeshComponent& BreechRocket, UStaticMeshComponent& TrayRocket)
	{
		Sleeve.SetRelativeTransform(Pose.Sleeve);
		Tray.SetRelativeTransform(Pose.Tray);
		BreechRocket.SetRelativeTransform(Pose.BreechRocket);
		TrayRocket.SetRelativeTransform(Pose.TrayRocket);
		// Not their visibility, which follows the launcher's.
		BreechRocket.SetHiddenInGame(!Pose.bBreechRocket);
		TrayRocket.SetHiddenInGame(!Pose.bTrayRocket);
	};
	Place(*WorldSleeve, *WorldTray, *WorldBreechRocket, *WorldTrayRocket);
	if (IsFirstPerson(this))
	{
		Place(*ViewSleeve, *ViewTray, *ViewBreechRocket, *ViewTrayRocket);
	}
	OutBodyOffset = Pose.BodyOffset;
	return Pose.Held;
}

void ASweepSnipeCharacter::UpdateBodyThrow()
{
	// On the server too, like the reload: the damage sections follow the arm.
	using namespace SweepSnipe;
	float Time, ReleaseSeconds, ThrowSeconds;
	Grenades->GetShownThrow(Time, ReleaseSeconds, ThrowSeconds);
	const ThrowAnimation::FPose Throw = ThrowAnimation::EvaluateBody(Vitals->IsDead() ? 0.f : Time, ReleaseSeconds, ThrowSeconds);
	BodyMesh->SetThrow(Throw);

	WorldGrenade->SetVisibility(Throw.bHoldingGrenade);
	if (Throw.bHoldingGrenade)
	{
		FTransform InHand = Throw.Grenade.GetRelativeTransform(Throw.LeftHand.Grip);
		InHand.SetScale3D(FVector(AStickyGrenade::GetMeshScale()));
		WorldGrenade->SetRelativeTransform(InHand);
	}
}

void ASweepSnipeCharacter::UpdateBodyMelee()
{
	// On the server too, for the damage sections.
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	BodyMesh->SetMelee(SweepSnipe::MeleeAnimation::EvaluateBody(Vitals->IsDead() ? 0.f : Melee->GetSwingTime(), Settings.MeleeHitSeconds, Settings.MeleeSeconds));
}

void ASweepSnipeCharacter::SplitWorldRifle(bool bSplit)
{
	// The bolt and magazine are the first-person rifle's. A dedicated server shows neither.
	if (GetNetMode() == NM_DedicatedServer || bSplit == (WorldMagazine->GetStaticMesh() != nullptr))
	{
		return;
	}
	WorldRifle->SetStaticMesh(bSplit ? WorldRifleFrameAsset.Get() : WorldRifleAsset.Get());
	WorldBolt->SetStaticMesh(bSplit ? ViewBolt->GetStaticMesh().Get() : nullptr);
	WorldMagazine->SetStaticMesh(bSplit ? ViewMagazine->GetStaticMesh().Get() : nullptr);
}

void ASweepSnipeCharacter::UpdateViewRifle(const SweepSnipe::ReloadAnimation::FPose& Pose, const SweepSnipe::RecoilAnimation::FPose& Recoil)
{
	using namespace SweepSnipe;
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const float ThrowTime = Vitals->IsDead() ? 0.f : Grenades->GetThrowTime();
	const ThrowAnimation::FPose Throw = ThrowAnimation::Evaluate(ThrowTime, Settings.GrenadeReleaseSeconds, Settings.GrenadeThrowSeconds);

	const MeleeAnimation::FPose Swing = MeleeAnimation::Evaluate(Vitals->IsDead() ? 0.f : Melee->GetSwingTime(), Settings.MeleeHitSeconds, Settings.MeleeSeconds);

	const LauncherAnimation::FSwitchPose Switch = LauncherAnimation::EvaluateSwitch(Vitals->IsDead() ? 1.f : WeaponSlots->GetSwitchFraction());

	const FTransform& Rest = bLauncherShown ? ViewLauncherRest : ViewRifleRest;
	const FTransform InView((Switch.Turn.Quaternion() * Throw.RifleTurn.Quaternion() * Swing.RifleTurn.Quaternion() * Recoil.RifleTurn.Quaternion() * Pose.RifleTurn.Quaternion() * Rest.GetRotation()).GetNormalized(),
		Rest.GetLocation() + Switch.Offset + Throw.RifleOffset + Swing.RifleOffset + Recoil.RifleOffset + Pose.RifleOffset, Rest.GetScale3D());
	if (bLauncherShown)
	{
		ViewLauncher->SetRelativeTransform(InView); // UpdateLauncher has placed its pieces.
	}
	else
	{
		ViewRifle->SetRelativeTransform(InView);
		ViewBolt->SetRelativeTransform(Pose.Bolt);
		ViewMagazine->SetRelativeTransform(Pose.Magazine);
	}

	// There's no reloading during a throw, so the left hand does one or the other. The arms hang from the rifle.
	ReloadAnimation::FHand LeftHand = Pose.LeftHand;
	if (Throw.LeftHand.Weight > 0.f)
	{
		LeftHand = Throw.LeftHand;
		LeftHand.Grip = LeftHand.Grip.GetRelativeTransform(InView);
		LeftHand.ForearmDirection = InView.InverseTransformVectorNoScale(LeftHand.ForearmDirection);
	}
	ViewArms->SetHands(LeftHand, Pose.RightHand, Recoil.ElbowLag);

	ViewGrenade->SetVisibility(Throw.bHoldingGrenade);
	if (Throw.bHoldingGrenade)
	{
		ViewGrenade->SetRelativeTransform(FTransform(Throw.Grenade.GetRotation(), Throw.Grenade.GetLocation(), FVector(AStickyGrenade::GetMeshScale())));
	}
}

FVector ASweepSnipeCharacter::ViewRifleToWorld(const FVector& OnRifle) const
{
	FMinimalViewInfo View;
	Camera->GetCameraView(0.f, View); // Also turns the camera, and the rifle with it, to where the player looks now.
	return View.TransformWorldToFirstPerson(ViewRifle->GetComponentTransform().TransformPosition(OnRifle), /*bIgnoreFirstPersonScale*/ true);
}

bool ASweepSnipeCharacter::GetShownMuzzle(FVector& OutLocation) const
{
	const bool bFirstPerson = SweepSnipe::IsFirstPerson(this);
	const UStaticMeshComponent* Shown = bFirstPerson ? ViewRifle : WorldRifle;
	const UStaticMesh* RifleMesh = Shown->GetStaticMesh();
	if (!RifleMesh || bLauncherShown || (bFirstPerson && Rifle->IsScoped()))
	{
		return false;
	}
	const FVector OnRifle(RifleMesh->GetBoundingBox().Max.X, 0.0, RifleBoreHeightCm);
	OutLocation = bFirstPerson ? ViewRifleToWorld(OnRifle) : Shown->GetComponentTransform().TransformPosition(OnRifle);
	return true;
}

void ASweepSnipeCharacter::EjectCasing()
{
	if (Vitals->IsDead())
	{
		return;
	}
	FTransform Port;
	if (SweepSnipe::IsFirstPerson(this) && !Rifle->IsScoped())
	{
		const FVector Location = ViewRifleToWorld(AShellCasing::EjectionPort); // First, as it brings the rifle up to date.
		Port = ViewRifle->GetComponentTransform();
		Port.SetLocation(Location);
	}
	else
	{
		// Scoped, the owner sees no rifle: the casing just drops beside them.
		Port = WorldRifle->GetComponentTransform();
		Port.SetLocation(Port.TransformPosition(AShellCasing::EjectionPort));
	}
	AShellCasing::Eject(GetWorld(), Port, GetPawnViewLocation(), GetVelocity());
}

void ASweepSnipeCharacter::FellOutOfWorld(const UDamageType& DamageType)
{
	if (HasAuthority())
	{
		Vitals->ApplyFall();
	}
}

void ASweepSnipeCharacter::HandleDeadChanged()
{
	const bool bDead = Vitals->IsDead();
	DamageSections->SetHittable(!bDead);
	if (bDead)
	{
		UpdateTeamColors(); // For the corpse, if nothing has ticked yet.
		SplitWorldRifle(false); // It drops whole.
		StopReload();
		if (HasAuthority() && Launcher->IsCarried())
		{
			ALauncherPickup::Drop(*GetWorld(), GetActorLocation(), GetActorRotation().Yaw, GetVelocity(), Launcher->GetRockets());
			Launcher->Lose();
		}
		// The ragdoll takes over from the body, which hides until the respawn.
		const FDeathBlow& Blow = Vitals->GetDeathBlow();
		// The rifle falls from the hands or the back. A launcher drops as a pickup.
		ACorpse* Corpse = ACorpse::Spawn(*GetMesh(), bLauncherShown ? BackGun : WorldRifle, GetVelocity(), Blow);
		for (const UStaticMeshComponent* Grenade : BeltGrenades)
		{
			if (Corpse && Grenade->GetVisibleFlag())
			{
				Corpse->Wear(*Grenade);
			}
		}
		if (SweepSnipe::IsLocalHuman(this) || GetWorld()->IsPlayingReplay()) // Where whoever watches may only later look through these eyes.
		{
			DeathCamera.Start(*GetWorld(), GetPawnViewLocation(), GetViewRotation(), Corpse, Blow.bFell);
		}
	}
	GetMesh()->SetVisibility(!bDead, true);
	OwnerBody->SetVisibility(!bDead, true);
	ViewRifle->SetVisibility(!bDead && !bLauncherShown, true);
	ViewLauncher->SetVisibility(!bDead && bLauncherShown, true);
	GetCharacterMovement()->SetMovementMode(bDead ? MOVE_None : MOVE_Walking);
	GetCapsuleComponent()->SetCollisionEnabled(bDead ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	CorpsePusher->SetCollisionEnabled(bDead ? ECollisionEnabled::NoCollision : ECollisionEnabled::PhysicsOnly);
}

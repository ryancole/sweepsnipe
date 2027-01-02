// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/Corpse.h"
#include "Algo/AnyOf.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Combat/Explosion.h"
#include "Combat/Knock.h"
#include "Combat/MeleeMath.h"
#include "Combat/VitalsComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Effects/ShotAudio.h"
#include "EngineUtils.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsControlComponent.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/ConstraintInstance.h"
#include "Settings/SweepSnipeSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeCorpse, Log, All);

namespace
{
	const FName RagdollProfile(TEXT("Ragdoll"));

	/** Roll of the dropped rifle around its barrel (deg/s): about a quarter turn in the time it falls. */
	constexpr float RifleDropSpin = 200.f;

	/** The rifle's box is much bigger than the rifle, so its mass can't come from its volume. */
	constexpr float RifleMassKg = 8.f;

	constexpr float GroundFriction = 1.5f;

	/** How fast (cm/s) something is squeezed out of a player who is already inside it, such as one respawning on it. */
	constexpr float MaxDepenetrationSpeed = 150.f;

	/** Bullets leave younger corpses alone: the shot that made one can arrive after it, and already pushed it. */
	constexpr float ShotGraceSeconds = 0.2f;

	/** Share of CorpseShotSpeed that a bullet gives the whole ragdoll, on top of the part it hits. */
	constexpr float WholeBodyShotFraction = 0.4f;

	/**
	 * How hard a knock is: the speed (cm/s) it would give the whole body, so a flailing hand counts for less than the
	 * back. In an ordinary fall the hip lands at about 40 to 70 and the rest at 12 to 40. Softer than the first is silent; the second plays at full volume.
	 */
	constexpr float ThudMinSpeed = 12.f;
	constexpr float ThudFullSpeed = 70.f;
	constexpr float ThudMinVolume = 0.25f;

	/** Parts that land closer together than this make one thud. Shorter than a frame at 30 fps, or slow machines would lose some. */
	constexpr double ThudMinInterval = 0.025;

	/** Only a body part that just landed thuds, and only once. One lying there keeps touching, with gaps shorter than the second value. */
	constexpr double ThudLandingSeconds = 0.1;
	constexpr double ThudContactGapSeconds = 0.2;

	/** A corpse this far under the Kill Z is out of anyone's sight (cm). */
	constexpr double FallenDepth = 10000.0;

	/** Shares of CorpseTension in the limbs. Less than in the back, or the legs stay up in the air and the arms still hold a rifle that's gone. */
	constexpr float LegTensionFraction = 0.6f;
	constexpr float ArmTensionFraction = 0.35f;

	/** Share of CorpseTensionSeconds after a headshot. */
	constexpr float HeadshotTensionFraction = 0.7f;

	/** How far a headshot bends the back, as a share of what a body shot does, and the other way: after the head, along the shot. */
	constexpr float HeadshotBackFraction = -0.8f;

	const FName MuscleSet(TEXT("Muscles"));

	/**
	 * How far the muscles bend each joint from the pose the body died in, in degrees: the top of it forward, or the knee and foot back.
	 * Forward is how far the back folds up (1) or arches (-1).
	 */
	float GetFold(const FString& Bone, float Forward)
	{
		if (Bone.StartsWith(TEXT("spine_")) || Bone.StartsWith(TEXT("neck_")) || Bone == TEXT("head"))
		{
			return 14.f * Forward;
		}
		return Bone.StartsWith(TEXT("thigh_")) ? -35.f : Bone.StartsWith(TEXT("calf_")) ? 65.f : 0.f;
	}

	/** The bone the head damage section sits on. */
	FName HeadBone()
	{
		const FDamageSectionDef* Head = USweepSnipeSettings::Get().DamageSections.FindByPredicate(
			[](const FDamageSectionDef& Def) { return Def.Type == EDamageSection::Head; });
		return Head ? Head->BoneA : NAME_None;
	}
}

ACorpse::ACorpse()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false; // Only while the muscles let go (Tense).

	// The Ragdoll profile is a PhysicsBody; shots only trace world geometry, so it doesn't stop them. It meets pawns only
	// through their pushers (ConfigurePusher).
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionProfileName(RagdollProfile);
	Mesh->bReceivesDecals = false; // Bullet marks belong to the ground it lies on.
	Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Mesh->OnComponentHit.AddDynamic(this, &ACorpse::OnHit);
	SetRootComponent(Mesh);

	Muscles = CreateDefaultSubobject<UPhysicsControlComponent>(TEXT("Muscles"));
	Muscles->PrimaryComponentTick.bStartWithTickEnabled = false;

	RifleBox = CreateDefaultSubobject<UBoxComponent>(TEXT("RifleBox"));
	RifleBox->SetupAttachment(Mesh);
	RifleBox->SetCollisionEnabled(ECollisionEnabled::NoCollision); // Until there's a rifle to drop.

	RifleMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RifleMesh"));
	RifleMesh->SetupAttachment(RifleBox);
	RifleMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RifleMesh->bReceivesDecals = false;

	Material = CreateDefaultSubobject<UPhysicalMaterial>(TEXT("Material"));
	Material->Friction = GroundFriction;
	Material->bOverrideFrictionCombineMode = true;
	Material->FrictionCombineMode = EFrictionCombineMode::Max;
}

void ACorpse::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const float Left = IsTense() ? 1.f - GetGameTimeSinceCreation() / TensionSeconds : 0.f;
	if (Left <= 0.f)
	{
		TensionSeconds = 0.f;
		Muscles->DestroyControlsInSet(MuscleSet);
		Muscles->SetComponentTickEnabled(false);
		SetActorTickEnabled(false);
		return;
	}
	FPhysicsControlMultiplier Multiplier;
	Multiplier.AngularStrengthMultiplier = Left;
	Muscles->SetControlMultipliersInSet(MuscleSet, Multiplier);
}

void ACorpse::FellOutOfWorld(const UDamageType& DamageType)
{
	if (GetActorLocation().Z < GetWorld()->GetWorldSettings()->KillZ - FallenDepth)
	{
		Super::FellOutOfWorld(DamageType);
	}
}

ACorpse* ACorpse::Spawn(const USkeletalMeshComponent& Body, const UStaticMeshComponent* Rifle, const FVector& Velocity, const FDeathBlow& Blow)
{
	UWorld* World = Body.GetWorld();
	const float Lifetime = USweepSnipeSettings::Get().CorpseSeconds;
	if (!World || World->GetNetMode() == NM_DedicatedServer || Lifetime <= 0.f)
	{
		return nullptr;
	}
	const USkeletalMesh* Asset = Body.GetSkeletalMeshAsset();
	if (!Asset || !Asset->GetPhysicsAsset())
	{
		UE_LOG(LogSweepSnipeCorpse, Warning, TEXT("%s has no physics asset, so it can't leave a ragdoll."), *GetNameSafe(Asset));
		return nullptr;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ACorpse* Corpse = World->SpawnActor<ACorpse>(StaticClass(), Body.GetComponentTransform(), Params);
	if (!Corpse)
	{
		return nullptr;
	}
	Corpse->SetLifeSpan(Lifetime);
	Corpse->CopyPose(Body);
	Corpse->Push(Velocity, Blow);
	Corpse->Tense(Body, Blow);
	if (Rifle && Rifle->GetStaticMesh())
	{
		Corpse->DropRifle(*Rifle, Velocity);
	}
	ShotAudio::PlayDeathCry(Corpse->Mesh, HeadBone(), Blow.bFell);
	return Corpse;
}

void ACorpse::OnHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit)
{
	// The ground and walls only, not its own limbs or a player shoving it.
	const ECollisionChannel Other = OtherComponent ? OtherComponent->GetCollisionObjectType() : ECC_WorldStatic;
	if (Other != ECC_WorldStatic && Other != ECC_WorldDynamic)
	{
		return;
	}
	if (OtherComponent && !OtherComponent->IsQueryCollisionEnabled())
	{
		return; // Only there for bodies to come to rest in, like Ropeway's cloud: soft.
	}
	const double Now = GetWorld()->GetTimeSeconds();
	FContact& Contact = Contacts.FindOrAdd(Hit.MyBoneName);
	if (Contact.Last < 0.0 || Now - Contact.Last > ThudContactGapSeconds)
	{
		Contact.Start = Now;
		Contact.bThudded = false;
	}
	Contact.Last = Now;
	if (Contact.bThudded || Now - Contact.Start > ThudLandingSeconds)
	{
		return;
	}

	const TArray<FSoftObjectPath>& Sounds = USweepSnipeSettings::Get().BodyThudSounds;
	// Lying still, the ground pushes back against a frame of gravity: that's no knock.
	const float Resting = FMath::Abs(GetWorld()->GetGravityZ()) * GetWorld()->GetDeltaSeconds();
	const float Speed = NormalImpulse.Size() / FMath::Max(Mesh->GetMass(), 1.f) - Resting;
	if (Sounds.IsEmpty() || Speed < ThudMinSpeed || Now - LastThudTime < ThudMinInterval)
	{
		return;
	}
	LastThudTime = Now;
	Contact.bThudded = true;

	// At random, but never the same one twice running.
	int32 Index = FMath::RandHelper(Sounds.Num());
	if (Index == LastThudIndex)
	{
		Index = (Index + 1) % Sounds.Num();
	}
	LastThudIndex = Index;
	UE_LOG(LogSweepSnipeCorpse, Verbose, TEXT("%s: %s thuds at %.0f cm/s, %.2f s after death, sound %d"), *GetName(), *Hit.MyBoneName.ToString(), Speed, GetGameTimeSinceCreation(), Index + 1);
	const float Volume = FMath::GetMappedRangeValueClamped(FVector2f(ThudMinSpeed, ThudFullSpeed), FVector2f(ThudMinVolume, 1.f), Speed);
	ShotAudio::PlayAt(GetWorld(), Sounds[Index], Hit.ImpactPoint, Volume, FMath::FRandRange(0.94f, 1.06f));
}

FVector ACorpse::GetCenter() const
{
	return Mesh->Bounds.Origin;
}

void ACorpse::CopyPose(const USkeletalMeshComponent& Source)
{
	Mesh->SetSkeletalMesh(Source.GetSkeletalMeshAsset());
	for (int32 Index = 0; Index < Source.GetNumMaterials(); ++Index)
	{
		Mesh->SetMaterial(Index, Source.GetMaterial(Index)); // In their team's colors.
	}
	// Still warm on rifle thermal screens.
	Mesh->SetRenderCustomDepth(Source.bRenderCustomDepth);
	Mesh->SetCustomDepthStencilValue(Source.CustomDepthStencilValue);

	// Freeze the same animation frame: bones without a physics body (fingers) keep this pose.
	const UAnimSingleNodeInstance* SourceAnim = Source.GetSingleNodeInstance();
	if (SourceAnim && SourceAnim->CurrentAsset)
	{
		Mesh->PlayAnimation(SourceAnim->CurrentAsset, false);
		if (UAnimSingleNodeInstance* Anim = Mesh->GetSingleNodeInstance())
		{
			FVector BlendPosition, FilteredPosition;
			SourceAnim->GetBlendSpaceState(BlendPosition, FilteredPosition);
			Anim->SetBlendSpacePosition(BlendPosition);
			Anim->SetPosition(SourceAnim->GetCurrentTime(), false);
			Anim->SetPlaying(false);
		}
	}
	Mesh->TickAnimation(0.f, false);
	Mesh->RefreshBoneTransforms();

	// Then put every body exactly where its bone was.
	Mesh->SetAllBodiesNotifyRigidBodyCollision(true); // SetNotifyRigidBodyCollision skips the component's own flag, which the bones need too.
	Mesh->SetSimulatePhysics(true);
	for (FBodyInstance* Body : Mesh->Bodies)
	{
		if (Body && Body->IsValidBodyInstance())
		{
			const FName Bone = Mesh->GetBoneName(Body->InstanceBoneIndex);
			Body->SetBodyTransform(Source.GetSocketTransform(Bone, RTS_World), ETeleportType::ResetPhysics);
			Body->SetMaxDepenetrationVelocity(MaxDepenetrationSpeed);
			Body->SetPhysMaterialOverride(Material);
		}
	}
}

void ACorpse::Push(const FVector& Velocity, const FDeathBlow& Blow)
{
	if (Blow.bFell)
	{
		Mesh->SetAllUseCCD(true); // Fast enough by the end to go through what it lands on.
		Mesh->SetAllPhysicsLinearVelocity(Velocity); // Nothing hit them: they just go on falling.
		Mesh->WakeAllRigidBodies();
		return;
	}
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const FVector Direction = FVector(Blow.Direction).GetSafeNormal();
	if (Blow.Weapon == EWeaponKind::Rifle)
	{
		// A bullet only hits one part. The joints drag the rest after it.
		Mesh->SetAllPhysicsLinearVelocity(Velocity);
		if (FBodyInstance* HitBody = FindShotBody(Blow))
		{
			HitBody->SetLinearVelocity(Direction * Settings.CorpseBulletSpeed, true);
		}
		Mesh->WakeAllRigidBodies();
		return;
	}
	// Explosions and melee attacks throw all of it, and the nearest part harder.
	Mesh->SetAllPhysicsLinearVelocity(Velocity + Direction * Settings.CorpsePushSpeed + FVector::UpVector * Settings.CorpseLiftSpeed);

	if (FBodyInstance* HitBody = Mesh->GetBodyInstance(Mesh->FindClosestBone(Blow.Location, nullptr, 0.f, true)))
	{
		HitBody->SetLinearVelocity(Direction * Settings.CorpseHitSpeed, true);
	}
	Mesh->WakeAllRigidBodies();
}

FBodyInstance* ACorpse::FindShotBody(const FDeathBlow& Blow) const
{
	if (Blow.Section == EDamageSection::Head)
	{
		return Mesh->GetBodyInstance(HeadBone());
	}
	// The hit was found on rewound targets, so a moving body may be well away from it. So only look along the section that
	// was hit, from its second bone up to its first: the torso's has several bodies.
	const TArray<FDamageSectionDef>& Sections = USweepSnipeSettings::Get().DamageSections;
	const FReferenceSkeleton& Skeleton = Mesh->GetSkeletalMeshAsset()->GetRefSkeleton();
	TArray<FName, TInlineAllocator<8>> Bones;
	if (Sections.IsValidIndex(Blow.Part))
	{
		const FDamageSectionDef& Section = Sections[Blow.Part];
		const int32 First = Skeleton.FindBoneIndex(Section.BoneA);
		int32 Bone = Section.BoneB.IsNone() ? First : Skeleton.FindBoneIndex(Section.BoneB);
		for (; Bone != INDEX_NONE && Bone != First; Bone = Skeleton.GetParentIndex(Bone))
		{
			Bones.Add(Skeleton.GetBoneName(Bone));
		}
		Bones.Add(Section.BoneA);
	}
	FBodyInstance* Nearest = nullptr;
	double NearestDistance = TNumericLimits<double>::Max();
	for (FBodyInstance* Body : Mesh->Bodies)
	{
		if (!Body || !Body->IsValidBodyInstance() || (!Bones.IsEmpty() && !Bones.Contains(Mesh->GetBoneName(Body->InstanceBoneIndex))))
		{
			continue;
		}
		const double Distance = FVector::DistSquared(Body->GetCOMPosition(), Blow.Location);
		if (Distance < NearestDistance)
		{
			Nearest = Body;
			NearestDistance = Distance;
		}
	}
	return Nearest;
}

void ACorpse::Tense(const USkeletalMeshComponent& Source, const FDeathBlow& Blow)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const bool bHeadshot = !Blow.bFell && Blow.Section == EDamageSection::Head;
	TensionSeconds = Settings.CorpseTensionSeconds * (bHeadshot ? HeadshotTensionFraction : 1.f);
	if (TensionSeconds <= 0.f || Settings.CorpseTension <= 0.f)
	{
		TensionSeconds = 0.f;
		return;
	}

	const USkeletalMesh* Asset = Source.GetSkeletalMeshAsset();
	const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
	// The character's right: its mesh faces along Y.
	const FVector ToRight = -Source.GetComponentTransform().GetUnitAxis(EAxis::X);
	const FVector Front = Source.GetComponentTransform().GetUnitAxis(EAxis::Y);
	// A hit on the body from the front folds it up, and one from behind arches it. One on the head does the opposite.
	const float Forward = -FVector::DotProduct(FVector(Blow.Direction).GetSafeNormal(), Front) * (bHeadshot ? HeadshotBackFraction : 1.f);
	auto IsOn = [&Skeleton](int32 Bone, const TCHAR* Left, const TCHAR* Right)
	{
		return Algo::AnyOf(TArray<int32, TInlineAllocator<2>>{ Skeleton.FindBoneIndex(Left), Skeleton.FindBoneIndex(Right) },
			[&](int32 Limb) { return Limb != INDEX_NONE && (Bone == Limb || Skeleton.BoneIsChildOf(Bone, Limb)); });
	};
	for (const FConstraintInstance* Joint : Mesh->Constraints)
	{
		const FName Child = Joint ? Joint->ConstraintBone1 : NAME_None;
		const FName Parent = Joint ? Joint->ConstraintBone2 : NAME_None;
		const int32 ChildIndex = Skeleton.FindBoneIndex(Child);
		if (ChildIndex == INDEX_NONE || !Mesh->GetBodyInstance(Child) || !Mesh->GetBodyInstance(Parent))
		{
			continue;
		}
		// The physics asset also ties the shins to the hips. Only the joints between neighbours have muscles.
		int32 Neighbour = Skeleton.GetParentIndex(ChildIndex);
		while (Neighbour != INDEX_NONE && !Mesh->GetBodyInstance(Skeleton.GetBoneName(Neighbour)))
		{
			Neighbour = Skeleton.GetParentIndex(Neighbour);
		}
		if (Neighbour == INDEX_NONE || Skeleton.GetBoneName(Neighbour) != Parent)
		{
			continue;
		}
		const float Share = IsOn(ChildIndex, TEXT("thigh_l"), TEXT("thigh_r")) ? LegTensionFraction
			: IsOn(ChildIndex, TEXT("upperarm_l"), TEXT("upperarm_r")) ? ArmTensionFraction : 1.f;
		FPhysicsControlData Muscle;
		Muscle.AngularStrength = Settings.CorpseTension * Share;
		Muscle.bUseSkeletalAnimation = false; // That's only the animation. What was seen had more done to it in code.
		Muscle.bDisableCollision = true; // Between the two, as the joint has it.
		FPhysicsControlTarget Pose;
		const FQuat ParentRotation = Source.GetSocketTransform(Parent, RTS_World).GetRotation();
		const float Fold = Blow.bFell ? 0.f : GetFold(Child.ToString(), Forward); // After a fall there's nothing to fold round.
		Pose.TargetOrientation = (ParentRotation.Inverse() * FQuat(ToRight, FMath::DegreesToRadians(Fold)) * Source.GetSocketTransform(Child, RTS_World).GetRotation()).Rotator();
		Muscles->CreateControl(Mesh, Parent, Mesh, Child, Muscle, Pose, MuscleSet);
	}
	Muscles->SetComponentTickEnabled(true);
	SetActorTickEnabled(true);
}

void ACorpse::DropRifle(const UStaticMeshComponent& Source, const FVector& Velocity)
{
	const FBox Bounds = Source.GetStaticMesh()->GetBoundingBox();
	const FTransform SourceTransform = Source.GetComponentTransform();
	RifleMesh->SetStaticMesh(Source.GetStaticMesh());
	RifleMesh->SetRelativeLocation(-Bounds.GetCenter());

	RifleBox->SetBoxExtent(Bounds.GetExtent());
	RifleBox->SetWorldTransform(FTransform(SourceTransform.GetRotation(), SourceTransform.TransformPosition(Bounds.GetCenter()), SourceTransform.GetScale3D()));
	RifleBox->SetCollisionProfileName(RagdollProfile);
	// It starts in the hands, overlapping the body: colliding would fling both apart.
	RifleBox->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
	RifleBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	RifleBox->SetMassOverrideInKg(NAME_None, RifleMassKg);
	RifleBox->SetPhysMaterialOverride(Material);
	RifleBox->SetSimulatePhysics(true);
	RifleBox->BodyInstance.SetMaxDepenetrationVelocity(MaxDepenetrationSpeed);
	RifleBox->SetPhysicsLinearVelocity(Velocity);
	// Roll it as it falls, or it lands balanced upright on its magazine.
	RifleBox->SetPhysicsAngularVelocityInDegrees(RifleBox->GetForwardVector() * RifleDropSpin);
}

void ACorpse::Wear(const UStaticMeshComponent& Worn)
{
	UStaticMeshComponent* Copy = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	Copy->SetStaticMesh(Worn.GetStaticMesh());
	for (int32 Index = 0; Index < Worn.GetNumMaterials(); ++Index)
	{
		Copy->SetMaterial(Index, Worn.GetMaterial(Index));
	}
	Copy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Copy->bReceivesDecals = false;
	Copy->SetupAttachment(Mesh, Worn.GetAttachSocketName());
	Copy->SetRelativeTransform(Worn.GetRelativeTransform());
	Copy->RegisterComponent();
}

void ACorpse::ConfigurePusher(UCapsuleComponent& Capsule, UCapsuleComponent& Pusher)
{
	Capsule.SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);

	Pusher.InitCapsuleSize(Capsule.GetUnscaledCapsuleRadius(), Capsule.GetUnscaledCapsuleHalfHeight());
	Pusher.SetupAttachment(&Capsule);
	Pusher.SetCollisionObjectType(ECC_Pawn);
	Pusher.SetCollisionResponseToAllChannels(ECR_Ignore);
	Pusher.SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
	Pusher.SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	Pusher.SetGenerateOverlapEvents(false);
	Pusher.SetCanEverAffectNavigation(false);
	Pusher.CanCharacterStepUpOn = ECB_No;
}

void ACorpse::PushAlongPath(UWorld* World, TConstArrayView<FVector> Path)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const float Speed = USweepSnipeSettings::Get().CorpseShotSpeed;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(SweepSnipeCorpseShot), /*bTraceComplex*/ false);
	TArray<const UPrimitiveComponent*, TInlineAllocator<4>> Pushed;
	for (int32 Index = 0; Index + 1 < Path.Num(); ++Index)
	{
		const FVector Direction = (Path[Index + 1] - Path[Index]).GetSafeNormal();
		TArray<FHitResult> Hits;
		World->LineTraceMultiByObjectType(Hits, Path[Index], Path[Index + 1], FCollisionObjectQueryParams(ECC_PhysicsBody), Params);
		for (const FHitResult& Hit : Hits)
		{
			// Only the first body part the bullet reaches on each corpse.
			UPrimitiveComponent* Component = Hit.GetComponent();
			const ACorpse* Corpse = Cast<ACorpse>(Hit.GetActor());
			if (!Corpse || Corpse->GetGameTimeSinceCreation() < ShotGraceSeconds || Pushed.Contains(Component))
			{
				continue;
			}
			if (FBodyInstance* Body = Component->GetBodyInstance(Hit.BoneName))
			{
				if (Component == Corpse->Mesh)
				{
					// One body part alone can't shift the weight of the rest.
					Corpse->Mesh->SetAllPhysicsLinearVelocity(Direction * Speed * WholeBodyShotFraction, true);
				}
				Body->AddImpulseAtPosition(Direction * Speed * Body->GetBodyMass(), Hit.ImpactPoint);
				Pushed.Add(Component);
			}
		}
	}
}

void ACorpse::PushFromBlast(UWorld* World, const FVector& Center, float Radius)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const float Speed = USweepSnipeSettings::Get().CorpseHitSpeed;
	for (TActorIterator<ACorpse> It(World); It; ++It)
	{
		// The ones this explosion made can arrive before it, and already have their push.
		if (It->GetGameTimeSinceCreation() < ShotGraceSeconds)
		{
			continue;
		}
		It->Mesh->AddRadialImpulse(Center, Radius, Speed, RIF_Linear, true);
		if (It->RifleBox->IsSimulatingPhysics())
		{
			It->RifleBox->AddRadialImpulse(Center, Radius, Speed, RIF_Linear, true);
		}
	}
}

void ACorpse::PushRiflesFromMelee(UWorld* World, const SweepSnipe::Ballistics::FAimSample& View)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	for (TActorIterator<ACorpse> It(World); It; ++It)
	{
		UBoxComponent* Rifle = It->RifleBox;
		const FVector Middle = Rifle->GetComponentLocation();
		if (Rifle->IsSimulatingPhysics() && SweepSnipe::Melee::IsInReach(View, Middle, Settings.MeleeItemReachCm, Settings.MeleeAngleDegrees)
			&& SweepSnipe::Explosions::IsExposed(*World, View.Origin, Middle))
		{
			const FVector Impulse = (Middle - View.Origin).GetSafeNormal() * Settings.MeleeImpulse;
			Rifle->AddImpulse(SweepSnipe::Knock::VelocityFrom(Impulse, RifleMassKg, Settings.KnockMaxSpeed, true), NAME_None, true);
		}
	}
}

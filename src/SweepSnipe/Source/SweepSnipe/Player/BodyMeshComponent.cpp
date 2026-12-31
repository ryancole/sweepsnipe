// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/BodyMeshComponent.h"
#include "Animation/AnimationAsset.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Player/ForeEndGrip.h"
#include "Player/LimbPose.h"
#include "Settings/SweepSnipeSettings.h"

namespace
{
	/** Knees that must bend further bend this way (cm, mesh space: +Y is forward). */
	constexpr float KneeForward = 20.f;

	/** How far the head turns up or down with the aim: necks don't bend as far as players look (degrees). */
	constexpr float HeadPitchLimit = 50.f;

	/** An arm is never quite straight, or the elbow would snap as it locks (fraction of its length). */
	constexpr double StraightestArm = 0.99;

	/** How far a shoulder moves to help its arm reach (cm). */
	constexpr double FurthestShoulderPush = 12.0;

	/** How far the chest turns to stand behind the gun (degrees). */
	constexpr float FurthestSquaring = 60.f;

	/** Where the elbow of a throwing arm points from the shoulder: along the aim, X forward, Y right, Z up (cm). */
	const FVector ThrowElbow(-10.f, -30.f, -15.f);

	/** Up by this many degrees. In mesh space, where +Y is forward and +X left. */
	FQuat PitchTurn(float Degrees)
	{
		return FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Degrees));
	}

	double ArmLength(const TArray<FTransform>& Pose, const SweepSnipe::LimbPose::FLimb& Arm)
	{
		const FVector Elbow = Pose[Arm.Lower].GetLocation();
		return FVector::Dist(Pose[Arm.Upper].GetLocation(), Elbow) + FVector::Dist(Elbow, Pose[Arm.End].GetLocation());
	}

	/** Lower than this, the hips would be on the ground: the body leans forward instead (cm). */
	constexpr float LowestHips = 24.f;

	/** The top of the head as shots hit it, in the pose's space; it fits the helmet. */
	float HeadTop(const FReferenceSkeleton& Skeleton, const TArray<FTransform>& Pose)
	{
		float Top = 0.f;
		for (const FDamageSectionDef& Section : USweepSnipeSettings::Get().DamageSections)
		{
			const int32 BoneA = Section.Type == EDamageSection::Head ? Skeleton.FindBoneIndex(Section.BoneA) : INDEX_NONE;
			if (BoneA != INDEX_NONE)
			{
				const int32 OwnBoneB = Section.BoneB.IsNone() ? INDEX_NONE : Skeleton.FindBoneIndex(Section.BoneB);
				const FTransform& B = Pose[OwnBoneB != INDEX_NONE ? OwnBoneB : BoneA];
				Top = FMath::Max(Top, float(FMath::Max(Pose[BoneA].TransformPosition(Section.OffsetA).Z, B.TransformPosition(Section.OffsetB).Z)) + Section.Radius);
			}
		}
		return Top;
	}

	FTransform Blend(const FTransform& From, const FTransform& To, float Weight)
	{
		FTransform Result;
		Result.Blend(From, To, Weight);
		return Result;
	}
}

void UBodyMeshComponent::SetRifle(UStaticMeshComponent* InRifle, FName InRifleHandBone, UAnimationAsset* InStance)
{
	Rifle = InRifle;
	RifleHandBone = InRifleHandBone;
	RifleInHand = InRifle->GetRelativeTransform();
	if (GetSkeletalMeshAsset() && InStance)
	{
		PlayAnimation(InStance, false);
		Stop();
		SetPosition(0.f, false);
		TickAnimation(0.f, false);
		RefreshBoneTransforms();
		Stance = GetComponentSpaceTransforms();
	}
}

void UBodyMeshComponent::SetHeldGun(UStaticMeshComponent* Gun, const FVector& InHoldOffset, bool bInForeEndGrip)
{
	Rifle = Gun;
	HoldOffset = InHoldOffset;
	bForeEndGrip = bInForeEndGrip;
}

void UBodyMeshComponent::SetReload(const SweepSnipe::ReloadAnimation::FPose& InReload)
{
	Reload = InReload;
	bReloading = true;
}

void UBodyMeshComponent::FinalizeBoneTransform()
{
	TArray<FTransform>& Pose = GetEditableComponentSpaceTransforms();
	AimHead(Pose);
	Lower(Pose);
	PoseRifle(Pose);
	Super::FinalizeBoneTransform();
}

FVector UBodyMeshComponent::GetHeadCenter() const
{
	for (const FDamageSectionDef& Section : USweepSnipeSettings::Get().DamageSections)
	{
		if (Section.Type == EDamageSection::Head)
		{
			const FTransform A = GetSocketTransform(Section.BoneA);
			const FTransform B = Section.BoneB.IsNone() ? A : GetSocketTransform(Section.BoneB);
			return (A.TransformPosition(Section.OffsetA) + B.TransformPosition(Section.OffsetB)) * 0.5;
		}
	}
	return GetSocketLocation(TEXT("head"));
}

void UBodyMeshComponent::AimHead(TArray<FTransform>& Pose)
{
	const USkeletalMesh* Asset = GetSkeletalMeshAsset();
	const int32 Neck = Asset ? Asset->GetRefSkeleton().FindBoneIndex(TEXT("neck_01")) : INDEX_NONE;
	if (Neck == INDEX_NONE || Pose.Num() != Asset->GetRefSkeleton().GetNum() || AimPitch == 0.f)
	{
		return;
	}
	const FVector Base = Pose[Neck].GetLocation();
	const FQuat Turn = PitchTurn(FMath::Clamp(AimPitch, -HeadPitchLimit, HeadPitchLimit));
	SweepSnipe::LimbPose::FMoves Moves;
	Moves.Add(Neck, FTransform(Turn, Base - Turn.RotateVector(Base)));
	SweepSnipe::LimbPose::MoveBones(Asset->GetRefSkeleton(), Pose, Moves);
}

void UBodyMeshComponent::Lower(TArray<FTransform>& Pose)
{
	using namespace SweepSnipe;
	const USkeletalMesh* Asset = GetSkeletalMeshAsset();
	if (!Asset || Pose.Num() != Asset->GetRefSkeleton().GetNum())
	{
		return;
	}
	const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
	const int32 Pelvis = Skeleton.FindBoneIndex(TEXT("pelvis"));
	const int32 Spine = Skeleton.FindBoneIndex(TEXT("spine_01"));
	const int32 Head = Skeleton.FindBoneIndex(TEXT("head"));
	const LimbPose::FLimb Legs[] = { LimbPose::FLimb::Leg(Skeleton, true), LimbPose::FLimb::Leg(Skeleton, false) };
	if (Pelvis == INDEX_NONE || Spine == INDEX_NONE || Head == INDEX_NONE || !Legs[0].IsValid() || !Legs[1].IsValid())
	{
		return;
	}
	if (Leader)
	{
		HipDrop = Leader->HipDrop;
		LeanRadians = Leader->LeanRadians;
	}
	else
	{
		const float Drop = MaxHeight > 0.f ? FMath::Max(HeadTop(Skeleton, Pose) - MaxHeight, 0.f) : 0.f;
		HipDrop = FMath::Min(Drop, FMath::Max(float(Pose[Pelvis].GetLocation().Z) - LowestHips, 0.f));
		// The head swings forward and down around the base of the spine, staying level.
		const FVector Reach = Pose[Head].GetLocation() - Pose[Spine].GetLocation();
		const double Length = FMath::Sqrt(Reach.Y * Reach.Y + Reach.Z * Reach.Z);
		LeanRadians = Drop > HipDrop && Length > 1.0
			? FMath::Max(float(FMath::Acos(FMath::Clamp((Reach.Z - (Drop - HipDrop)) / Length, 0.0, 1.0)) - FMath::Atan2(Reach.Y, Reach.Z)), 0.f) : 0.f;
	}
	if (HipDrop <= 0.f && LeanRadians <= 0.f)
	{
		return;
	}

	// The hips sink and the knees bend; the feet stay where the animation puts them.
	const FVector Down(0.f, 0.f, -HipDrop);
	LimbPose::FMoves Moves;
	Moves.Add(Pelvis, FTransform(Down));
	if (LeanRadians > 0.f)
	{
		const FVector Base = Pose[Spine].GetLocation();
		const FQuat Lean = PitchTurn(-FMath::RadiansToDegrees(LeanRadians));
		auto Leaned = [&](const FVector& Point) { return Base + Lean.RotateVector(Point - Base) + Down; };
		Moves.Add(Spine, FTransform(Lean, Leaned(FVector::ZeroVector)));
		Moves.Add(Head, FTransform(Leaned(Pose[Head].GetLocation()) - Pose[Head].GetLocation()));
	}
	for (const LimbPose::FLimb& Leg : Legs)
	{
		LimbPose::Reach(Pose, Leg, Pose[Leg.Upper].GetLocation() + Down, Pose[Leg.Lower].GetLocation() + FVector(0.f, KneeForward, 0.f), Pose[Leg.End], Moves);
	}
	LimbPose::MoveBones(Skeleton, Pose, Moves);
}

void UBodyMeshComponent::PoseRifle(TArray<FTransform>& Pose)
{
	using namespace SweepSnipe;
	const USkeletalMesh* Asset = GetSkeletalMeshAsset();
	if (!Asset || !Rifle || Pose.Num() != Asset->GetRefSkeleton().GetNum() || Stance.Num() != Pose.Num())
	{
		return;
	}
	const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
	const int32 RifleHand = Skeleton.FindBoneIndex(RifleHandBone);
	const LimbPose::FLimb LeftArm = LimbPose::FLimb::Arm(Skeleton, true);
	const LimbPose::FLimb RightArm = LimbPose::FLimb::Arm(Skeleton, false);
	if (RifleHand == INDEX_NONE || !LeftArm.IsValid() || !RightArm.IsValid())
	{
		return;
	}

	// Running and crouching turn the right shoulder forward, into the stock: the chest turns back to face as in the stance.
	auto ShoulderYaw = [&](const TArray<FTransform>& In)
	{
		const FVector Across = In[LeftArm.Upper].GetLocation() - In[RightArm.Upper].GetLocation();
		return FMath::RadiansToDegrees(FMath::Atan2(Across.Y, Across.X));
	};
	const float Squaring = FMath::Clamp(float(FMath::FindDeltaAngleDegrees(ShoulderYaw(Pose), ShoulderYaw(Stance))), -FurthestSquaring, FurthestSquaring);
	LimbPose::TwistTorso(Skeleton, Pose, Squaring + Throw.TorsoTwist + Melee.TorsoTwist + Recoil.TorsoTwist);

	// Held as in the stance from the right shoulder, where the stock rests, whichever way the shoulders lean. It turns to the
	// aim about the point midway between them, and the hands and elbows turn with it, so they stay in reach.
	auto Shoulders = [&](const TArray<FTransform>& In) { return (In[LeftArm.Upper].GetLocation() + In[RightArm.Upper].GetLocation()) * 0.5f; };
	const FTransform StanceRifle = RifleInHand * Stance[RifleHand];
	const FQuat Aim = PitchTurn(AimPitch);
	const FVector Pivot = Pose[RightArm.Upper].GetLocation() + Shoulders(Stance) - Stance[RightArm.Upper].GetLocation();
	FTransform NewRifle(Aim * StanceRifle.GetRotation(), Pivot + Aim.RotateVector(StanceRifle.GetLocation() - Shoulders(Stance)));
	NewRifle = FTransform(HoldOffset) * NewRifle;

	// Where each hand is on the gun.
	const FTransform LeftOnGun = bForeEndGrip ? ForeEndGrip::Hand() : Stance[LeftArm.End].GetRelativeTransform(StanceRifle);
	const FTransform RightOnGun = Stance[RightArm.End].GetRelativeTransform(StanceRifle);

	// Aimed steeply up, the fore-end can be out of the left arm's reach: the gun comes back to it.
	const FVector LeftShoulder = Pose[LeftArm.Upper].GetLocation();
	const FVector ToForeEnd = (LeftOnGun * NewRifle).GetLocation() - LeftShoulder;
	const double LeftReach = ArmLength(Pose, LeftArm) * StraightestArm + FurthestShoulderPush;
	NewRifle.AddToTranslation(-ToForeEnd.GetSafeNormal() * FMath::Max(ToForeEnd.Size() - LeftReach, 0.0));

	if (bReloading)
	{
		NewRifle = FTransform(Reload.RifleTurn * RifleMovement, Reload.RifleOffset * RifleMovement) * NewRifle;
	}

	// At rest these change nothing. A throw is never during a reload.
	NewRifle = FTransform(Throw.RifleTurn * RifleMovement, Throw.RifleOffset * RifleMovement) * NewRifle;
	NewRifle = FTransform(Recoil.RifleTurn, Recoil.RifleOffset) * NewRifle;
	NewRifle = FTransform(Melee.RifleTurn, Melee.RifleOffset) * NewRifle;
	NewRifle = FTransform(SwitchTurn * RifleMovement, SwitchOffset * RifleMovement) * NewRifle;
	// Along the aim, X forward and Y right, from between the shoulders.
	const FTransform AimSpace(Aim * FRotator(0.f, 90.f, 0.f).Quaternion(), Shoulders(Pose));

	LimbPose::FMoves Moves;
	auto Hold = [&](const LimbPose::FLimb& Arm, const ReloadAnimation::FHand& Held)
	{
		// The hand keeps its place on the rifle, or goes to what it holds.
		FTransform Hand = &Arm == &LeftArm ? LeftOnGun : RightOnGun;
		if (bReloading)
		{
			Hand = Blend(Hand, Held.Grip, Held.Weight);
		}
		Hand = Hand * NewRifle;
		const float ThrowWeight = &Arm == &LeftArm ? Throw.LeftHand.Weight : 0.f;
		if (ThrowWeight > 0.f)
		{
			Hand = Blend(Hand, Throw.LeftHand.Grip * AimSpace, ThrowWeight);
		}

		const FVector Shoulder = Pose[Arm.Upper].GetLocation();
		const FVector StanceElbow = Aim.RotateVector(Stance[Arm.Lower].GetLocation() - Stance[Arm.Upper].GetLocation());
		const FVector Elbow = Shoulder + FMath::Lerp(StanceElbow, AimSpace.TransformVectorNoScale(ThrowElbow), ThrowWeight);

		// A running torso twists the shoulders away from the rifle: one pushes forward when its arm is too short.
		const FVector ToHand = Hand.GetLocation() - Shoulder;
		const FVector Push = ToHand.GetSafeNormal() * FMath::Clamp(ToHand.Size() - ArmLength(Pose, Arm) * StraightestArm, 0.0, FurthestShoulderPush);
		Moves.Add(Skeleton.GetParentIndex(Arm.Upper), FTransform(Push * 0.5)); // The collarbone, halfway.
		LimbPose::Reach(Pose, Arm, Shoulder + Push, Elbow + Push, Hand, Moves);
	};
	Hold(LeftArm, Reload.LeftHand);
	Hold(RightArm, Reload.RightHand);
	LimbPose::MoveBones(Skeleton, Pose, Moves);

	// Close the fingers as in the stance.
	TArray<int32, TInlineAllocator<128>> HandOf;
	HandOf.Init(INDEX_NONE, Pose.Num());
	for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
	{
		const int32 Parent = Skeleton.GetParentIndex(Bone);
		if (Bone == LeftArm.End || Bone == RightArm.End)
		{
			HandOf[Bone] = Bone;
		}
		else if (Parent != INDEX_NONE && HandOf[Parent] != INDEX_NONE)
		{
			HandOf[Bone] = HandOf[Parent];
			Pose[Bone] = Stance[Bone].GetRelativeTransform(Stance[HandOf[Bone]]) * Pose[HandOf[Bone]];
		}
	}

	if (bForeEndGrip)
	{
		// Only while it's on the gun: the stance's fingers fit a magazine or a grenade better.
		ForeEndGrip::Wrap(Skeleton, Pose, LeftArm.End, 1.f - FMath::Max(bReloading ? Reload.LeftHand.Weight : 0.f, Throw.LeftHand.Weight));
	}
	LimbPose::OpenFingers(Skeleton, Pose, LeftArm.End, Throw.LeftHand.Open);

	// It hangs from the hand, which may have let go of it.
	Rifle->SetRelativeTransform(NewRifle.GetRelativeTransform(Pose[RifleHand]));
}

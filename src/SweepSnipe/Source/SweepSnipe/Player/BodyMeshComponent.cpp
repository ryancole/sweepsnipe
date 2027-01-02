// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/BodyMeshComponent.h"
#include "Animation/AnimationAsset.h"
#include "AnimationRuntime.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/ScopeExit.h"
#include "Player/ForeEndGrip.h"
#include "Player/LimbPose.h"
#include "Settings/SweepSnipeSettings.h"

namespace
{
	/** Knees that must bend further bend this way (cm, mesh space: +Y is forward). */
	constexpr float KneeForward = 20.f;

	/**
	 * Legs tucked up in the air, left then right, from the hip joint (cm, mesh space: +X is left, +Y forward): thighs a little
	 * above level, which puts the knees in front of the lower chest, and shins hanging from them. The feet are no lower than
	 * on the ground, so they clear what the player jumps onto.
	 */
	const FVector TuckedFoot[] = { FVector(2.f, 22.f, -19.f), FVector(-2.f, 9.f, -18.f) };
	const FVector TuckedKnee[] = { FVector(6.f, 38.f, 21.f), FVector(-7.f, 42.f, 10.f) };

	/** How far the hips go round with the feet in a turn on the spot; the legs turn the rest of the way. */
	constexpr float HipsFollowFeet = 0.7f;

	/** A planted leg is never quite straight, and the hips dip this far at most to let it reach (fraction of its length, cm). */
	constexpr double StraightestLeg = 0.998;
	constexpr double FurthestHipDip = 5.0;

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

	double LimbLength(const TArray<FTransform>& Pose, const SweepSnipe::LimbPose::FLimb& Limb)
	{
		const FVector Joint = Pose[Limb.Lower].GetLocation();
		return FVector::Dist(Pose[Limb.Upper].GetLocation(), Joint) + FVector::Dist(Joint, Pose[Limb.End].GetLocation());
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
	EaseAir(Pose);
	AimHead(Pose);
	Lower(Pose);
	TurnLegs(Pose);

	HitPose.Reset();
	SweepSnipe::FlinchAnimation::FPose Flinch;
	if (!Hits.IsEmpty())
	{
		const double Now = GetWorld()->GetTimeSeconds();
		Hits.RemoveAll([Now](const SweepSnipe::FlinchAnimation::FHit& Hit) { return Now < Hit.Time || Now > Hit.Time + SweepSnipe::FlinchAnimation::FlinchSeconds; });
		Flinch = SweepSnipe::FlinchAnimation::Evaluate(Hits, Now);
	}
	if (!Flinch.IsRest())
	{
		HitPose = Pose;
		PoseRifle(HitPose, {});
		PushChest(Pose, Flinch.Push);
	}
	PoseRifle(Pose, Flinch); // Last, as it also places the rifle.
	Super::FinalizeBoneTransform();
}

void UBodyMeshComponent::AddHit(const FVector& Location, const FVector& Direction)
{
	const int32 Chest = GetBoneIndex(TEXT("spine_04"));
	if (Chest == INDEX_NONE || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	SweepSnipe::FlinchAnimation::FHit& Hit = Hits.AddDefaulted_GetRef();
	Hit.Direction = GetComponentTransform().InverseTransformVectorNoScale(Direction.GetSafeNormal());
	Hit.Offset = GetComponentTransform().InverseTransformVectorNoScale(Location - GetBoneTransform(Chest).GetLocation());
	Hit.Time = GetWorld()->GetTimeSeconds();
}

FTransform UBodyMeshComponent::GetHitTransform(FName Bone) const
{
	const int32 Index = GetBoneIndex(Bone);
	return HitPose.IsValidIndex(Index) ? HitPose[Index] * GetComponentTransform() : GetSocketTransform(Bone, RTS_World);
}

void UBodyMeshComponent::PushChest(TArray<FTransform>& Pose, const FVector& Push)
{
	const USkeletalMesh* Asset = GetSkeletalMeshAsset();
	if (!Asset || Pose.Num() != Asset->GetRefSkeleton().GetNum())
	{
		return;
	}
	const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
	const int32 Waist = Skeleton.FindBoneIndex(TEXT("spine_02"));
	const int32 Chest = Skeleton.FindBoneIndex(TEXT("spine_04"));
	const int32 Neck = Skeleton.FindBoneIndex(TEXT("neck_01"));
	if (Waist == INDEX_NONE || Chest == INDEX_NONE || Neck == INDEX_NONE)
	{
		return;
	}
	SweepSnipe::LimbPose::FMoves Moves;
	Moves.Add(Waist, FTransform(Push * 0.5));
	Moves.Add(Chest, FTransform(Push));
	Moves.Add(Neck, FTransform::Identity); // The head is what others aim at.
	SweepSnipe::LimbPose::MoveBones(Skeleton, Pose, Moves);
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

void UBodyMeshComponent::EaseAir(TArray<FTransform>& Pose)
{
	using namespace SweepSnipe;
	if (AirTransition.bFalling != bWasFalling)
	{
		bWasFalling = AirTransition.bFalling;
		PoseBefore = LastPose;
	}
	ON_SCOPE_EXIT { LastPose = Pose; };
	const USkeletalMesh* Asset = GetSkeletalMeshAsset();
	if (!Asset || Pose.Num() != Asset->GetRefSkeleton().GetNum() || PoseBefore.Num() != Pose.Num() || (AirTransition.Before <= 0.f && AirTransition.Dip <= 0.f))
	{
		return;
	}
	const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
	const int32 Pelvis = Skeleton.FindBoneIndex(TEXT("pelvis"));
	const int32 Waist = Skeleton.FindBoneIndex(TEXT("spine_02"));
	const int32 Chest = Skeleton.FindBoneIndex(TEXT("spine_04"));
	const LimbPose::FLimb Legs[] = { LimbPose::FLimb::Leg(Skeleton, true), LimbPose::FLimb::Leg(Skeleton, false) };
	if (Pelvis == INDEX_NONE || Waist == INDEX_NONE || Chest == INDEX_NONE || !Legs[0].IsValid() || !Legs[1].IsValid())
	{
		return;
	}
	const double Ground[] = { Pose[Legs[0].End].GetLocation().Z, Pose[Legs[1].End].GetLocation().Z };
	if (AirTransition.Before > 0.f)
	{
		// Each bone relative to its parent, or the limbs would shorten on the way.
		const TArray<FTransform> Target = Pose;
		for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
		{
			const int32 Parent = Skeleton.GetParentIndex(Bone);
			if (Parent == INDEX_NONE)
			{
				Pose[Bone] = Blend(Target[Bone], PoseBefore[Bone], AirTransition.Before);
			}
			else
			{
				Pose[Bone] = Blend(Target[Bone].GetRelativeTransform(Target[Parent]), PoseBefore[Bone].GetRelativeTransform(PoseBefore[Parent]), AirTransition.Before) * Pose[Parent];
			}
		}
	}

	if (AirTransition.bFalling)
	{
		return;
	}

	// The feet get to the ground and the hips sink between them and the chest, which stays: the head is what others aim at.
	const FVector Down(0.f, 0.f, -AirTransition.Dip);
	LimbPose::FMoves Moves;
	Moves.Add(Pelvis, FTransform(Down));
	Moves.Add(Waist, FTransform(Down * 0.5));
	Moves.Add(Chest, FTransform::Identity);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const LimbPose::FLimb& Leg = Legs[Side];
		FTransform Foot = Pose[Leg.End];
		FVector Place = Foot.GetLocation();
		Place.Z = FMath::Lerp(Ground[Side], Place.Z, double(AirTransition.FootHeight));
		Foot.SetLocation(Place);
		const FVector Knee = Pose[Leg.Lower].GetLocation() + Down + FVector(0.f, KneeForward * FMath::Min(AirTransition.Dip / 4.f, 1.f), 0.f);
		LimbPose::Reach(Pose, Leg, Pose[Leg.Upper].GetLocation() + Down, Knee, Foot, Moves);
	}
	LimbPose::MoveBones(Skeleton, Pose, Moves);
}

void UBodyMeshComponent::AimHead(TArray<FTransform>& Pose)
{
	const USkeletalMesh* Asset = GetSkeletalMeshAsset();
	const int32 Neck = Asset ? Asset->GetRefSkeleton().FindBoneIndex(TEXT("neck_01")) : INDEX_NONE;
	const int32 Head = Asset ? Asset->GetRefSkeleton().FindBoneIndex(TEXT("head")) : INDEX_NONE;
	if (Neck == INDEX_NONE || Head == INDEX_NONE || Pose.Num() != Asset->GetRefSkeleton().GetNum() || (AimPitch == 0.f && HeadUp <= 0.f))
	{
		return;
	}
	const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
	if (HeadUp > 0.f)
	{
		// Upright is how the mesh stands in its reference pose, looking straight ahead.
		const FQuat Upright = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, Head).GetRotation();
		const float Top = HeadTop(Skeleton, Pose);
		FTransform NewHead = Pose[Head];
		NewHead.SetRotation(FQuat::Slerp(NewHead.GetRotation(), Upright, HeadUp));
		SweepSnipe::LimbPose::FMoves Straighten;
		Straighten.Add(Head, Pose[Head].Inverse() * NewHead);
		SweepSnipe::LimbPose::MoveBones(Skeleton, Pose, Straighten);
		// No taller for it, or more of a player would show over cover than they can see over.
		Straighten[Head] = FTransform(FVector(0.f, 0.f, Top - HeadTop(Skeleton, Pose)));
		SweepSnipe::LimbPose::MoveBones(Skeleton, Pose, Straighten);
	}
	const FVector Base = Pose[Neck].GetLocation();
	const FQuat Turn = PitchTurn(FMath::Clamp(AimPitch, -HeadPitchLimit, HeadPitchLimit));
	SweepSnipe::LimbPose::FMoves Moves;
	Moves.Add(Neck, FTransform(Turn, Base - Turn.RotateVector(Base)));
	SweepSnipe::LimbPose::MoveBones(Skeleton, Pose, Moves);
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
		Air = Leader->Air;
		Tuck = Leader->Tuck;
	}
	else
	{
		const float Stoop = MaxHeight > 0.f ? FMath::Max(HeadTop(Skeleton, Pose) - MaxHeight, 0.f) : 0.f;
		const float Drop = FMath::Lerp(Stoop, AirDrop, Air);
		HipDrop = FMath::Min(Drop, FMath::Max(float(Pose[Pelvis].GetLocation().Z) - LowestHips, 0.f));
		// The head swings forward and down around the base of the spine, staying level.
		const FVector Reach = Pose[Head].GetLocation() - Pose[Spine].GetLocation();
		const double Length = FMath::Sqrt(Reach.Y * Reach.Y + Reach.Z * Reach.Z);
		LeanRadians = Drop > HipDrop && Length > 1.0
			? FMath::Max(float(FMath::Acos(FMath::Clamp((Reach.Z - (Drop - HipDrop)) / Length, 0.0, 1.0)) - FMath::Atan2(Reach.Y, Reach.Z)), 0.f) : 0.f;
	}
	if (HipDrop <= 0.f && LeanRadians <= 0.f && Tuck <= 0.f)
	{
		return;
	}

	// The hips sink and the knees bend; the feet stay where the animation puts them or, in the air, come along and tuck up.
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
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const LimbPose::FLimb& Leg = Legs[Side];
		const FVector Hip = Pose[Leg.Upper].GetLocation() + Down;
		const FVector Along = Down * Air;
		const FVector Knee = Pose[Leg.Lower].GetLocation() + Along + FVector(0.f, KneeForward * (1.f - Air), 0.f);
		FTransform Foot = Pose[Leg.End];
		Foot.AddToTranslation(Along);
		Foot.SetLocation(FMath::Lerp(Foot.GetLocation(), Hip + TuckedFoot[Side], Tuck));
		LimbPose::Reach(Pose, Leg, Hip, FMath::Lerp(Knee, Hip + TuckedKnee[Side], Tuck), Foot, Moves);
	}
	LimbPose::MoveBones(Skeleton, Pose, Moves);
}

float UBodyMeshComponent::GetHeading() const
{
	return GetComponentTransform().GetUnitAxis(EAxis::Y).Rotation().Yaw;
}

void UBodyMeshComponent::TurnLegs(TArray<FTransform>& Pose)
{
	using namespace SweepSnipe;
	const USkeletalMesh* Asset = GetSkeletalMeshAsset();
	if (!Asset || Pose.Num() != Asset->GetRefSkeleton().GetNum())
	{
		return;
	}
	// From the heading now: it may have changed since the steps were worked out, and planted feet mustn't go with it.
	const float Heading = GetHeading();
	float Yaws[2];
	for (int32 Foot = 0; Foot < 2; ++Foot)
	{
		Yaws[Foot] = FMath::Clamp(FMath::FindDeltaAngleDegrees(Heading, TurnSteps.GetFoot(Foot).Yaw), -TurnInPlace::FurthestDegrees, TurnInPlace::FurthestDegrees);
	}
	if (FMath::IsNearlyZero(Yaws[0], 0.01f) && FMath::IsNearlyZero(Yaws[1], 0.01f) && TurnSteps.GetFoot(0).Lift < 0.01f && TurnSteps.GetFoot(1).Lift < 0.01f)
	{
		return;
	}

	const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
	const int32 Pelvis = Skeleton.FindBoneIndex(TEXT("pelvis"));
	const int32 Waist = Skeleton.FindBoneIndex(TEXT("spine_02"));
	const int32 Chest = Skeleton.FindBoneIndex(TEXT("spine_04"));
	const LimbPose::FLimb Legs[] = { LimbPose::FLimb::Leg(Skeleton, true), LimbPose::FLimb::Leg(Skeleton, false) };
	if (Pelvis == INDEX_NONE || Waist == INDEX_NONE || Chest == INDEX_NONE || !Legs[0].IsValid() || !Legs[1].IsValid())
	{
		return;
	}

	auto About = [](const FVector& Point, const FVector& Axis, float Degrees)
	{
		const FQuat Rotation(Axis, FMath::DegreesToRadians(Degrees));
		return FTransform(Rotation, Point - Rotation.RotateVector(Point));
	};
	// The hips go round with the feet and the chest stays on the aim, with everything above it: the head doesn't move.
	const FVector Ahead(0.f, TurnPivot, 0.f);
	const FVector Hips = Pose[Pelvis].GetLocation();
	const float HipYaw = (Yaws[0] + Yaws[1]) * 0.5f * HipsFollowFeet;
	FTransform HipTurn = About(Hips + Ahead, FVector::UpVector, HipYaw);

	FTransform FootTurns[2], Targets[2];
	double Dip = 0.0;
	for (int32 Foot = 0; Foot < 2; ++Foot)
	{
		const LimbPose::FLimb& Leg = Legs[Foot];
		FootTurns[Foot] = About(Ahead, FVector::UpVector, Yaws[Foot]);
		Targets[Foot] = Pose[Leg.End] * FootTurns[Foot];
		Targets[Foot].AddToTranslation(FVector(0.f, 0.f, TurnSteps.GetFoot(Foot).Lift));
		// No straighter than the animation has it, or than it can be.
		const FVector Before = Pose[Leg.Upper].GetLocation() - Pose[Leg.End].GetLocation();
		const FVector Now = HipTurn.TransformPosition(Pose[Leg.Upper].GetLocation()) - Targets[Foot].GetLocation();
		const double Longest = FMath::Max(LimbLength(Pose, Leg) * StraightestLeg, Before.Size());
		Dip = FMath::Max(Dip, Now.Z - FMath::Sqrt(FMath::Max(Longest * Longest - Now.SizeSquared2D(), 0.0)));
	}
	HipTurn.AddToTranslation(FVector(0.0, 0.0, -FMath::Min(Dip, FurthestHipDip)));
	const FVector HipShift = HipTurn.TransformPosition(Hips) - Hips;
	LimbPose::FMoves Moves;
	Moves.Add(Pelvis, HipTurn);
	Moves.Add(Waist, About(Hips, (Pose[Chest].GetLocation() - Hips).GetSafeNormal(), HipYaw * 0.5f) * FTransform(HipShift * 0.5));
	Moves.Add(Chest, FTransform::Identity);

	for (int32 Foot = 0; Foot < 2; ++Foot)
	{
		const LimbPose::FLimb& Leg = Legs[Foot];
		const float Lift = TurnSteps.GetFoot(Foot).Lift;
		// The knee points with the foot, and surely forward once it has to bend otherwise than in the animation.
		const float Bend = FMath::Min(FMath::Abs(Yaws[Foot]) / TurnInPlace::StartDegrees + Lift * 0.1f, 1.f);
		const FVector Root = HipTurn.TransformPosition(Pose[Leg.Upper].GetLocation());
		const FVector Knee = Pose[Leg.Lower].GetLocation() - Pose[Leg.Upper].GetLocation() + FVector(0.f, KneeForward * Bend, 0.f);
		LimbPose::Reach(Pose, Leg, Root, Root + FootTurns[Foot].TransformVector(Knee), Targets[Foot], Moves);
	}
	LimbPose::MoveBones(Skeleton, Pose, Moves);
}

void UBodyMeshComponent::PoseRifle(TArray<FTransform>& Pose, const SweepSnipe::FlinchAnimation::FPose& Flinch)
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
	LimbPose::TwistTorso(Skeleton, Pose, Squaring + Throw.TorsoTwist + Melee.TorsoTwist + Recoil.TorsoTwist + Flinch.TorsoTwist);

	// Held as in the stance from the right shoulder, where the stock rests, whichever way the shoulders lean. It turns to the
	// aim about the point midway between them, and the hands and elbows turn with it, so they stay in reach.
	auto Shoulders = [&](const TArray<FTransform>& In) { return (In[LeftArm.Upper].GetLocation() + In[RightArm.Upper].GetLocation()) * 0.5f; };
	const FTransform StanceRifle = RifleInHand * Stance[RifleHand];
	const FQuat Aim = PitchTurn(AimPitch);
	const FVector Pivot = Pose[RightArm.Upper].GetLocation() + Shoulders(Stance) - Stance[RightArm.Upper].GetLocation();
	FTransform NewRifle(Aim * StanceRifle.GetRotation(), Pivot + Aim.RotateVector(StanceRifle.GetLocation() - Shoulders(Stance)));
	NewRifle = FTransform(HoldOffset) * NewRifle;
	NewRifle.AddToTranslation(FVector(-CarryOffset.Y, CarryOffset.X, CarryOffset.Z)); // To mesh space.

	// Where each hand is on the gun.
	const FTransform LeftOnGun = bForeEndGrip ? ForeEndGrip::Hand() : Stance[LeftArm.End].GetRelativeTransform(StanceRifle);
	const FTransform RightOnGun = Stance[RightArm.End].GetRelativeTransform(StanceRifle);

	// Aimed steeply up, the fore-end can be out of the left arm's reach: the gun comes back to it.
	const FVector LeftShoulder = Pose[LeftArm.Upper].GetLocation();
	const FVector ToForeEnd = (LeftOnGun * NewRifle).GetLocation() - LeftShoulder;
	const double LeftReach = LimbLength(Pose, LeftArm) * StraightestArm + FurthestShoulderPush;
	NewRifle.AddToTranslation(-ToForeEnd.GetSafeNormal() * FMath::Max(ToForeEnd.Size() - LeftReach, 0.0));

	if (bReloading)
	{
		NewRifle = FTransform(Reload.RifleTurn * RifleMovement, Reload.RifleOffset * RifleMovement) * NewRifle;
	}

	// At rest these change nothing. A throw is never during a reload.
	NewRifle = FTransform(Throw.RifleTurn * RifleMovement, Throw.RifleOffset * RifleMovement) * NewRifle;
	NewRifle = FTransform(Recoil.RifleTurn, Recoil.RifleOffset) * NewRifle;
	NewRifle = FTransform(Flinch.RifleTurn) * NewRifle;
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
		FVector Push = ToHand.GetSafeNormal() * FMath::Clamp(ToHand.Size() - LimbLength(Pose, Arm) * StraightestArm, 0.0, FurthestShoulderPush);
		if (&Arm == &RightArm)
		{
			Push += AimSpace.TransformVectorNoScale(Recoil.RifleOffset); // The stock drives this one back.
		}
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

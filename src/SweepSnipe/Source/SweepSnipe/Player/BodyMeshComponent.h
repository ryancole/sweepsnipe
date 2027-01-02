// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "Player/AirTransition.h"
#include "Player/FlinchAnimation.h"
#include "Player/MeleeAnimation.h"
#include "Player/RecoilAnimation.h"
#include "Player/ReloadAnimation.h"
#include "Player/ThrowAnimation.h"
#include "Player/TurnInPlace.h"
#include "BodyMeshComponent.generated.h"

class UStaticMeshComponent;

/**
 * The body other players see, with a rifle in its hands. On top of whatever it's playing, it:
 * - holds the rifle at the shoulder as in the standing stance, or lower when told to, pointed where the player looks, with the
 *   chest turned to stand behind it, and turns the head with it:
 *   the running animations carry it low, and the crouched ones have empty hands;
 * - keeps its feet planted as it turns on the spot, twisting at the waist, until they step after it;
 * - stoops under a height, so a crouched player is no taller moving than still;
 * - eases into the falling animation as it leaves the ground and out of it as it lands, when its knees give;
 * - tucks its legs up when crouched in the air;
 * - reloads: the rifle moves from where it's held, and the arms reach for what the hands hold;
 * - throws grenades with the left hand, along the aim, with the rifle lowered in the right;
 * - takes the kick of a shot in the right shoulder;
 * - swings the rifle's stock round in a melee attack, with both hands on it.
 * It works on the finished pose, so the damage sections follow, on the server as on every client. All but the last:
 * - flinches when hit, which is only for show.
 */
UCLASS(ClassGroup = (SweepSnipe))
class SWEEPSNIPE_API UBodyMeshComponent : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	/**
	 * The rifle, already attached to InRifleHandBone where the animations hold it, and the animation whose first frame is
	 * the standing stance. Call once the mesh is set and before anything plays on it.
	 */
	void SetRifle(UStaticMeshComponent* InRifle, FName InRifleHandBone, UAnimationAsset* InStance);

	/**
	 * Hold this instead: something made to be held as the rifle is, attached as it was. HoldOffset moves it (and the hands on
	 * it) from the rifle's place, along the aim: X forward, Y right, Z up. With bInForeEndGrip the left hand wraps around the
	 * rifle's handguard (see ForeEndGrip.h); without, it's as the stance has it.
	 */
	void SetHeldGun(UStaticMeshComponent* Gun, const FVector& InHoldOffset, bool bInForeEndGrip);

	/**
	 * How far from there the gun is carried when it isn't at the eye: X forward, Y right, Z up from the body, however it's aimed (cm).
	 * HeadUp (0..1) holds the head upright, rather than bent to the gun as the animations have it. Shown from the next time the pose updates.
	 */
	void SetCarry(const FVector& Offset, float InHeadUp) { CarryOffset = Offset; HeadUp = InHeadUp; }

	/** The body sinks at the knees, then leans forward, to stay under this (cm above its feet). 0 for no limit. */
	void SetMaxHeight(float InMaxHeight) { MaxHeight = InMaxHeight; }

	/**
	 * On the ground, the feet stay where the animation has them as the body sinks. In the air (InAir, 0..1) the whole body
	 * goes down instead, by exactly InAirDrop (cm), and the legs tuck up under the hips as far as InTuck (0..1).
	 */
	void SetAir(float InAir, float InAirDrop, float InTuck) { Air = InAir; AirDrop = InAirDrop; Tuck = InTuck; }

	/** Sinks just as far as another body, whose head may be the only one shown. */
	void SetLeader(const UBodyMeshComponent* InLeader) { Leader = InLeader; }

	/** The middle of the head as shots hit it, in the world. */
	FVector GetHeadCenter() const;

	/** Degrees above level the player looks. Shown from the next time the pose updates. */
	void SetAimPitch(float InAimPitch) { AimPitch = InAimPitch; }

	/** Shown from the next time the pose updates. */
	void SetReload(const SweepSnipe::ReloadAnimation::FPose& InReload);
	void ClearReload() { bReloading = false; }

	/** From ThrowAnimation::EvaluateBody; its rest pose for no throw. Shown from the next time the pose updates. */
	void SetThrow(const SweepSnipe::ThrowAnimation::FPose& InThrow) { Throw = InThrow; }

	/** The way the body faces, in the world (degrees). */
	float GetHeading() const;

	/** Where the feet are in a turn on the spot. Shown from the next time the pose updates. */
	void SetTurn(const SweepSnipe::TurnInPlace::FTurn& InTurn) { TurnSteps = InTurn; }

	/** How high a step in a turn has each foot picked up (left, then right; cm). */
	float GetTurnLift(int32 Foot) const { return TurnSteps.GetFoot(Foot).Lift; }

	/** Shown from the next time the pose updates. */
	void SetAirTransition(const SweepSnipe::AirTransition::FPose& InTransition) { AirTransition = InTransition; }

	/** The body turns about a point this far in front of it, rather than about itself (cm). */
	void SetTurnPivot(float Ahead) { TurnPivot = Ahead; }

	/** From MeleeAnimation::EvaluateBody; its rest pose for no attack. Shown from the next time the pose updates. */
	void SetMelee(const SweepSnipe::MeleeAnimation::FPose& InMelee) { Melee = InMelee; }

	/** From RecoilAnimation::EvaluateBody; its rest pose for no shot. Shown from the next time the pose updates. */
	void SetRecoil(const SweepSnipe::RecoilAnimation::FPose& InRecoil) { Recoil = InRecoil; }

	/** From LauncherAnimation::EvaluateSwitch; its rest pose for no change of weapons. */
	void SetSwitch(const FVector& Offset, const FRotator& Turn) { SwitchOffset = Offset; SwitchTurn = Turn; }

	/** Flinch from a hit at Location going along Direction (world). Never on a dedicated server, which has nobody to show it to. A UFUNCTION for the scripts that picture it. */
	UFUNCTION()
	void AddHit(const FVector& Location, const FVector& Direction);

	/** Where a bone is for shots: without the flinch, which the server doesn't know of. */
	FTransform GetHitTransform(FName Bone) const;

	/** How much of the first-person rifle's movement this one makes: that is exaggerated to show the pieces to the player. */
	UPROPERTY(EditAnywhere, Category = "Reload", meta = (ClampMin = "0"))
	float RifleMovement = 0.5f;

protected:
	virtual void FinalizeBoneTransform() override;

private:
	void EaseAir(TArray<FTransform>& Pose);
	void AimHead(TArray<FTransform>& Pose);
	void Lower(TArray<FTransform>& Pose);
	void TurnLegs(TArray<FTransform>& Pose);
	void PushChest(TArray<FTransform>& Pose, const FVector& Push);
	void PoseRifle(TArray<FTransform>& Pose, const SweepSnipe::FlinchAnimation::FPose& Flinch);

	float MaxHeight = 0.f;
	float HipDrop = 0.f;
	float LeanRadians = 0.f;
	float Air = 0.f;
	float AirDrop = 0.f;
	float Tuck = 0.f;

	SweepSnipe::AirTransition::FPose AirTransition;
	/** As EaseAir last left it, and as it was when the body last left the ground or landed, in component space. */
	TArray<FTransform> LastPose;
	TArray<FTransform> PoseBefore;
	bool bWasFalling = false;

	SweepSnipe::TurnInPlace::FTurn TurnSteps;
	float TurnPivot = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<const UBodyMeshComponent> Leader;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Rifle;

	FName RifleHandBone;
	FTransform RifleInHand = FTransform::Identity;
	FVector HoldOffset = FVector::ZeroVector;
	FVector CarryOffset = FVector::ZeroVector;
	float HeadUp = 0.f;
	bool bForeEndGrip = false;

	/** The standing stance, in component space. */
	TArray<FTransform> Stance;
	float AimPitch = 0.f;

	SweepSnipe::ReloadAnimation::FPose Reload;
	bool bReloading = false;

	SweepSnipe::ThrowAnimation::FPose Throw;
	SweepSnipe::MeleeAnimation::FPose Melee;
	SweepSnipe::RecoilAnimation::FPose Recoil;
	FVector SwitchOffset = FVector::ZeroVector;

	TArray<SweepSnipe::FlinchAnimation::FHit> Hits;
	/** The pose without the flinch, in component space. Empty when there's none. */
	TArray<FTransform> HitPose;
	FRotator SwitchTurn = FRotator::ZeroRotator;
};

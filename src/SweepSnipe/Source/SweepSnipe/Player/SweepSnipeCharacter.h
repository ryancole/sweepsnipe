// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Player/DeathCamera.h"
#include "Replay/MatchReplay.h"
#include "SweepSnipeCharacter.generated.h"

class UCameraComponent;
class UStaticMeshComponent;
class UCapsuleComponent;
class UDamageSectionsComponent;
class UVitalsComponent;
class UGunComponent;
class URocketLauncherComponent;
class USniperRifleComponent;
class UWeaponSlotsComponent;
class UGrenadeComponent;
class UMeleeComponent;
class UAudioComponent;
class UBodyAnimationComponent;
class UBodyMeshComponent;
class UFootstepComponent;
class UScopeDisplayComponent;
class ULensReflectionComponent;
class UViewArmComponent;
struct FInputActionValue;

namespace SweepSnipe::RecoilAnimation { struct FPose; }
namespace SweepSnipe::ReloadAnimation
{
	struct FPose;
}

/**
 * The first-person player. Others see the full body (GetMesh); the owner sees their own body from the neck down
 * (OwnerBody, head and arms hidden) plus the rifle and their arms on it (ViewArms), rendered as first-person primitives
 * with their own field of view.
 * Hits only ever use the damage sections.
 */
UCLASS()
class SWEEPSNIPE_API ASweepSnipeCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ASweepSnipeCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;
	/** Below the map's Kill Z: dies like anyone else, instead of being removed. */
	virtual void FellOutOfWorld(const UDamageType& DamageType) override;

	/** The eye, eased between standing and crouched height; the camera sits here and the rifle fires from here. */
	virtual FVector GetPawnViewLocation() const override;
	/** The eye's view while alive, the death camera's once dead. */
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

	/**
	 * In a replay: what they saw at this moment, a tick late. The pawn's own view has the yaw smoothed, which blunts a flick.
	 * False without a recording of it.
	 */
	bool GetRecordedView(FVector& OutEye, FRotator& OutAim) const;
	virtual void PreReplicationForReplay(IRepChangedPropertyTracker& ChangedPropertyTracker) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;

	/**
	 * After crouching or standing up in the air has put the feet FeetRise higher (cm): the eye goes on from EyeBefore (its
	 * height in the world) and the body's head from where it was. The legs follow.
	 */
	void KeepHeadInAir(double EyeBefore, double FeetRise);

	/** The middle of the head as shots hit it, in the world. */
	FVector GetHeadCenter() const;

	USniperRifleComponent* GetRifle() const { return Rifle; }
	URocketLauncherComponent* GetLauncher() const { return Launcher; }
	UWeaponSlotsComponent* GetWeaponSlots() const { return WeaponSlots; }
	/** Whichever of the two is in the hands. */
	UGunComponent* GetHeldGun() const;
	/** The rifle in the body's hands, as others see it. */
	UStaticMeshComponent* GetWorldRifle() const { return WorldRifle; }
	/** Holds the rifle at the eye without the scope, for a staged fight. */
	void ShowAiming() { bShowAiming = true; }
	/** Dresses the body, and the owner's own body and arms, in a team's colors; INDEX_NONE for the model's own. Players get their team's by themselves, a staged fight has to say. */
	void ShowTeam(int32 Team);
	/** How far through a reload the hands are shown, 0..1; 0 for none. */
	float GetShownReload() const;

	/** The bore of the rifle's mesh, above its origin in cm (see scripts/blender/create_rifle.py). */
	static constexpr double RifleBoreHeightCm = 4.5;

	/** The end of the rifle's barrel in the world, where whoever is watching sees it. False if they see no rifle: it's scoped, or not in the hands. */
	bool GetShownMuzzle(FVector& OutLocation) const;
	UGrenadeComponent* GetGrenades() const { return Grenades; }
	UMeleeComponent* GetMelee() const { return Melee; }
	UVitalsComponent* GetVitals() const { return Vitals; }
	UDamageSectionsComponent* GetDamageSections() const { return DamageSections; }

protected:
	virtual void BeginPlay() override;

private:
	void OnMove(const FInputActionValue& Value);
	void OnLook(const FInputActionValue& Value);
	void OnJumpStarted();
	void OnJumpCompleted();
	void OnCrouchStarted();
	void OnCrouchCompleted();
	void OnFire();
	void OnZoom();
	void OnReload();
	void OnGrenade();
	void OnMelee();
	void OnSwitchWeapon();

	void HandleDeadChanged();
	void EjectCasing();

	/** Where a point on the first-person rifle, which is drawn with its own field of view and scale, appears in the world. */
	FVector ViewRifleToWorld(const FVector& OnRifle) const;
	void UpdateCamera(float DeltaSeconds);
	void StartReload();
	void StopReload();
	void CycleBolt();
	void ShowLauncherShot();
	void StartRecoil();
	void UpdateBody(float DeltaSeconds);
	/** Hands the body how low and how tucked up it is. */
	void PoseBodyHeight();
	float GetStandingHeight() const;
	/** Puts the gun to show in the hands. */
	void UpdateShownGun(float DeltaSeconds);
	/** Puts the other gun, if there is one, on the back, and the grenades not in the hand on the belt. */
	void UpdateCarried();
	void UpdateRifle();
	/** The launcher in the hands this far through a reload (0 for none): its moving pieces placed and their sounds played. Returns how it's held. */
	SweepSnipe::ReloadAnimation::FPose UpdateLauncher(float ReloadFraction, FVector& OutBodyOffset);
	void UpdateBodyThrow();
	void UpdateBodyMelee();
	/** Shows the player's team once it's known, and again if it changes. */
	void UpdateTeamColors();

	/** Keeps the crouched eye and head, which are above the capsule, out of low ceilings. */
	void UpdateDuck(float DeltaSeconds);
	void UpdateViewRifle(const SweepSnipe::ReloadAnimation::FPose& Pose, const SweepSnipe::RecoilAnimation::FPose& Recoil);

	/** Shows WorldRifle in pieces, for a reload or the bolt to move, or whole. */
	void SplitWorldRifle(bool bSplit);

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UCameraComponent> Camera;

	/** The owner's own body: same mesh and animation as GetMesh, head and arms hidden, seen only by the owner. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UBodyMeshComponent> OwnerBody;

	/** Rifle in the owner's view, drawn as a first-person primitive. Its bolt and magazine are apart, for the reload to move. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> ViewRifle;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> ViewBolt;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> ViewMagazine;

	/** The rocket launcher in the owner's view, and the pieces that move apart from it. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> ViewLauncher;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> ViewSleeve;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> ViewTray;

	/** The rocket in its breech and the one on its tray. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> ViewBreechRocket;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> ViewTrayRocket;

	/** The owner's arms on the gun shown, in the stance others see. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UViewArmComponent> ViewArms;

	/** The grenade in the owner's hand while they throw it, until the real one leaves. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> ViewGrenade;

	/** Rifle in the body's hands, for everyone else. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> WorldRifle;

	/** WorldRifle's moving pieces. Empty except while they move: the rest of the time it's one mesh, with LODs. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> WorldBolt;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> WorldMagazine;

	/** The rocket launcher in the body's hands, for everyone else. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> WorldLauncher;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> WorldSleeve;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> WorldTray;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> WorldBreechRocket;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> WorldTrayRocket;

	/** The grenade in the body's hand during a throw, for everyone else. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> WorldGrenade;

	/** The gun that isn't in the hands, on the body's back. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BackGun;

	/** The grenades carried, on the body's belt: one for each of GrenadesOnBelt. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TArray<TObjectPtr<UStaticMeshComponent>> BeltGrenades;

	/** The same on the body only the owner sees. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TArray<TObjectPtr<UStaticMeshComponent>> OwnerBeltGrenades;

	/** GetMesh, as what it is. */
	UPROPERTY(Transient)
	TObjectPtr<UBodyMeshComponent> BodyMesh;

	/** Shoves corpses and dropped rifles aside. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UCapsuleComponent> CorpsePusher;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UDamageSectionsComponent> DamageSections;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UVitalsComponent> Vitals;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<USniperRifleComponent> Rifle;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<URocketLauncherComponent> Launcher;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UWeaponSlotsComponent> WeaponSlots;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UGrenadeComponent> Grenades;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UMeleeComponent> Melee;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UBodyAnimationComponent> BodyAnimation;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UFootstepComponent> Footsteps;

	/** The thermal screen on the owner's rifle. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UScopeDisplayComponent> ScopeDisplay;

	/** What the glass of the owner's scope reflects. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<ULensReflectionComponent> LensReflection;

	/** How far behind the camera the owner's body sits, so looking down shows the legs in front of you (cm). */
	UPROPERTY(EditAnywhere, Category = "First Person")
	float OwnerBodyBackOffset = 30.f;

	/**
	 * Bones hidden (with everything below them in the hierarchy) on the body only you see. The camera sits inside the
	 * upper body, so by default only the hips and legs are left.
	 */
	UPROPERTY(EditAnywhere, Category = "First Person")
	TArray<FName> OwnerBodyHiddenBones = { TEXT("spine_03") };

	/** Field of view of first-person primitives (the rifle and arms). */
	UPROPERTY(EditAnywhere, Category = "First Person")
	float FirstPersonFieldOfView = 70.f;

	/** Seconds to blend between zoom levels. */
	UPROPERTY(EditAnywhere, Category = "First Person")
	float ZoomBlendSeconds = 0.06f;

	/** How quickly the eye eases to its new height after crouching or standing up (higher is faster). */
	UPROPERTY(EditAnywhere, Category = "First Person", meta = (ClampMin = "0"))
	float CrouchEyeInterpSpeed = 12.f;

	/** Eye height still to ease out after a crouch change (cm, relative to BaseEyeHeight). */
	float CrouchEyeOffset = 0.f;

	/** How far a low ceiling pushes the eye down (cm). */
	float EyeDuck = 0.f;

	/** The same for the top of the head, as others see it. */
	float BodyDuck = 0.f;

	/**
	 * The top of the head when crouched (cm), moving or still: how tall the kneeling animation is. The crouched walk is
	 * taller, which would show, and expose, a head that its player thinks is behind cover.
	 */
	UPROPERTY(EditAnywhere, Category = "Body", meta = (ClampMin = "0"))
	float CrouchedBodyHeight = 115.f;

	/** How far the body has gone down into a crouch (0..1). At once in the air, where it's the feet that come up. */
	float CrouchAlpha = 0.f;

	/** How far the body is into being in the air (0..1), where its feet aren't held by the ground. */
	float AirAlpha = 0.f;

	/** How far the legs are tucked up, crouched in the air (0..1). */
	float TuckAlpha = 0.f;

	/** Where the player looks, up or down, as the body shows it (degrees). */
	float AimPitch = 0.f;

	/** Where the body holds the rifle, from where its stance has the hands: far enough forward for the stock's pad to rest on the shoulder. */
	UPROPERTY(EditAnywhere, Category = "Body")
	FVector RifleHoldOffset = FVector(8.f, 0.f, 0.f);

	/** How far from there the body carries the rifle out of the scope: at the chest, from the body, X forward, Y right, Z up. It still points where the player aims. */
	UPROPERTY(EditAnywhere, Category = "Body")
	FVector RifleCarryOffset = FVector(4.f, 2.f, -22.f);

	/** From there up to the eye, or back. */
	UPROPERTY(EditAnywhere, Category = "Body", meta = (ClampMin = "0.01"))
	float RaiseSeconds = 0.2f;

	/** How far the rifle is on its way up to the eye (0..1). */
	float RaiseAlpha = 0.f;

	/** See ShowAiming. */
	bool bShowAiming = false;

	/** Where the body holds the rocket launcher, from where its stance has the hands: beside the head, which it would go through. */
	UPROPERTY(EditAnywhere, Category = "Body")
	FVector LauncherHoldOffset = FVector(0.f, 11.f, -2.f);

	/**
	 * Where the body carries what isn't in its hands, as it stands in the mesh's reference pose: +X is its left, +Y forward,
	 * +Z up from the feet (cm). The guns move with the chest, no higher than the head, standing or crouched, so they
	 * don't give away someone behind cover. The grenades move with the hips; the first is the last to be thrown.
	 */
	UPROPERTY(EditAnywhere, Category = "Body")
	FTransform RifleOnBack;

	UPROPERTY(EditAnywhere, Category = "Body")
	FTransform LauncherOnBack;

	UPROPERTY(EditDefaultsOnly, Category = "Body")
	TArray<FTransform> GrenadesOnBelt;

	/** Where the guns sit in the view when nothing moves them. */
	FTransform ViewRifleRest;
	FTransform ViewLauncherRest;

	/** Which gun is in the owner's view and in the body's hands. */
	bool bLauncherShown = false;

	/** When the reload being shown began on this machine; not set for none. In a replay it can be before the world did. */
	TOptional<double> ReloadStartTime;

	/** When the bolt last began to cycle after a shot, or the launcher last fired; negative for none. */
	double BoltCycleStartTime = -1.0;

	/** The launcher's reload being shown: the rockets in it before, and after. */
	int32 ReloadFromRockets = 0;
	int32 ReloadToRockets = 0;

	/** Its reload, as a fraction, and its shot, in seconds, as of the last frame: sounds between then and now are due. */
	float LastReloadFraction = 0.f;
	float LastShotSeconds = 0.f;

	/** When the rifle last fired; negative once it has settled from the kick. */
	double RecoilStartTime = -1.0;

	/** Someone else's reload, as the local player hears it. */
	TWeakObjectPtr<UAudioComponent> ReloadAudio;

	/** The whole rifle, for others. */
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> WorldRifleAsset;

	/** WorldRifle while its pieces move. */
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> WorldRifleFrameAsset;

	/** The whole launcher, for the back. */
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> WorldLauncherAsset;

	/** Kept loaded, so the first shot doesn't stall on it. */
	UPROPERTY(Transient)
	TObjectPtr<UObject> CasingAsset;

	/** Whose colors the body wears; INDEX_NONE for its own. */
	int32 ShownTeam = INDEX_NONE;

	FDeathCamera DeathCamera;

	/** Only replays get this. See GetRecordedView. */
	UPROPERTY(Replicated)
	FRecordedView RecordedView;

	/** In a replay: the latest of them. */
	SweepSnipe::Replay::FViewHistory RecordedViews;

	/** The gun's zoom when the camera was last updated, to hear it change when watching through these eyes. */
	int32 LastZoomIndex = INDEX_NONE;
};

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "AIController.h"
#include "Bot/BotMath.h"
#include "CoreMinimal.h"
#include "SweepSnipeBotController.generated.h"

class ASweepSnipeCharacter;
class UBotNavigationSubsystem;

/**
 * A bot: a player whose decisions are made on the server. It has a player state and the same character as everyone else,
 * and works it as a human does: it walks, turns its view, and presses the trigger, zoom, reload, grenade and melee keys. Every
 * rule and every hit is then the game's, and clients can't tell it from another player.
 *
 * It only acts on what a human in its place could know: what's in its field of view and not behind something, and
 * gunfire. How well it plays is an FBotSkill.
 */
UCLASS(NotPlaceable)
class SWEEPSNIPEMATCH_API ASweepSnipeBotController : public AAIController
{
	GENERATED_BODY()

public:
	ASweepSnipeBotController();

	void SetDifficulty(EBotDifficulty InDifficulty);
	EBotDifficulty GetDifficulty() const { return Difficulty; }

	virtual void Tick(float DeltaSeconds) override;
	/** Aims, in place of the engine's turning to face a focus. */
	virtual void UpdateControlRotation(float DeltaSeconds, bool bUpdatePawn = true) override;

protected:
	virtual void OnPossess(APawn* InPawn) override;

private:
	/** What it knows about an opponent. */
	struct FContact
	{
		TWeakObjectPtr<ASweepSnipeCharacter> Who;
		/** Where it thinks they are, and since when; negative for no idea. */
		FVector Location = FVector::ZeroVector;
		double Time = -1.0;
		/** When they came into view; negative while they aren't. */
		double InViewSince = -1.0;
		/** In view for long enough to have been noticed. */
		bool bSeen = false;
		/** Else only the body is. */
		bool bHeadInView = false;
		double LastShotHeard = -1.0;
	};

	enum class EErrand : uint8
	{
		None,
		/** Looking for someone. */
		Patrol,
		/** To where someone was last known to be. */
		Investigate,
		/** Out of someone's sight, for the shield to recharge. */
		TakeCover,
		FetchGrenade,
		FetchLauncher,
	};

	static const TCHAR* ErrandName(EErrand Errand);
	void ForgetEverything();

	// ---- Senses ----
	void UpdateContacts();
	bool HasClearView(const FVector& From, const FVector& To, const AActor* Target) const;
	const FContact* ChooseTarget() const;
	/** A living teammate is in the way of a shot at To, or within BlastCm of it. Everyone knows where their teammates are. */
	bool WouldHitTeammate(const FVector& To, float BlastCm = 0.f) const;

	// ---- Hands ----
	void UpdateWeapon(const FContact* Target);
	bool ThrowGrenadeAt(const FContact& Target);
	/** Whether the launcher is the gun for someone this far away. */
	bool WantsLauncher(const FContact* Target) const;
	/** With the launcher: where to aim to have a rocket meet them, at their feet if it can get there. */
	FVector RocketAimPoint(const FContact& Target) const;
	bool IsInMeleeRange(const FContact& Target) const;
	void StartAiming(double Delay);
	FVector AimPoint(const FContact& Target) const;

	// ---- Feet ----
	void UpdateMovement(const FContact* Target, float DeltaSeconds);
	bool FleeGrenade(FVector& OutDirection) const;
	/** Steps out of the way of a rocket it can see coming. */
	bool DodgeRocket(FVector& OutDirection) const;
	FVector Strafe(const FContact& Target);
	/** What to ask for to go in Direction: less speed while the way it was going would carry it off an edge or into a wall. */
	FVector ShedDrift(const FVector& Direction) const;
	void ChooseErrand(const FContact* Target);
	bool StartErrand(EErrand NewErrand, const FVector& Destination);
	bool FindCover(const FVector& From, FVector& OutPoint) const;
	/** Direction to walk along the path; zero at its end. */
	FVector FollowPath();
	void NoticeBeingStuck(bool bWantsToMove, float DeltaSeconds);

	ASweepSnipeCharacter* GetLivingCharacter() const;
	FVector GetFeet() const;
	UBotNavigationSubsystem* GetNavigation() const;

	EBotDifficulty Difficulty = EBotDifficulty::Normal;
	FBotSkill Skill;
	FRandomStream Random;

	TArray<FContact> Contacts;
	double NextLookTime = 0.0;

	// Aim
	TWeakObjectPtr<ASweepSnipeCharacter> TrackedPlayer;
	SweepSnipe::Bots::FTrackedPoint Track;
	bool bTrackingHead = false;
	TOptional<SweepSnipe::Bots::FSweepPlan> Sweep;
	bool bPressed = false;
	/** For the next shot: how far off it will be, and which way it sweeps. In degrees unscoped; zooming in shrinks them. */
	FVector2D AimError = FVector2D::ZeroVector;
	float SweepSide = 1.f;
	/** Not to shoot before this. */
	double SteadyTime = 0.0;
	/** Where the view was turning to last frame. */
	FRotator Goal = FRotator::ZeroRotator;
	bool bHasGoal = false;
	/** For a grenade: hold this aim until then. */
	FRotator ThrowAim = FRotator::ZeroRotator;
	double ThrowAimUntil = -1.0;
	double NextThrowTime = 0.0;
	double NextZoomTime = 0.0;
	/** Someone it sees has been close enough for a melee since then; negative for not. */
	double MeleeRangeSince = -1.0;
	float GlanceYaw = 0.f;
	double NextGlanceTime = 0.0;

	// Movement
	EErrand Errand = EErrand::None;
	double ErrandEndTime = 0.0;
	double NextErrandTime = 0.0;
	TArray<FVector> Path;
	int32 PathIndex = 0;
	FVector WalkDirection = FVector::ZeroVector;
	float StrafeSide = 1.f;
	double NextStrafeTime = 0.0;
	bool bStrafeCrouched = false;
	/** The path point it was last getting nearer to, and how near it had got. */
	int32 ProgressIndex = INDEX_NONE;
	double ProgressDistance = 0.0;
	float StuckSeconds = 0.f;
};

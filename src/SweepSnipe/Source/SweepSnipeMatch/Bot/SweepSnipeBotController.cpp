// Copyright Epic Games, Inc. All Rights Reserved.

#include "Bot/SweepSnipeBotController.h"
#include "Bot/BotNavigationSubsystem.h"
#include "Combat/RocketMath.h"
#include "Combat/SweepSnipeSimSubsystem.h"
#include "Combat/VitalsComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerStart.h"
#include "Player/BodyMeshComponent.h"
#include "Player/SweepSnipeCharacter.h"
#include "Player/SweepSnipeMovementComponent.h"
#include "Settings/SweepSnipeMatchSettings.h"
#include "Weapons/GrenadeComponent.h"
#include "Weapons/GrenadePickup.h"
#include "Weapons/LauncherPickup.h"
#include "Weapons/MeleeComponent.h"
#include "Weapons/Rocket.h"
#include "Weapons/RocketLauncherComponent.h"
#include "Weapons/SniperRifleComponent.h"
#include "Weapons/StickyGrenade.h"
#include "Weapons/WeaponSlotsComponent.h"
#include "World/SurgeVent.h"

using namespace SweepSnipe;

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeBot, Log, All);

namespace
{
	// How a bot behaves whatever its skill. What makes one better than another is in FBotSkill.

	/** Between looks around. Aiming itself is every frame. */
	constexpr double LookInterval = 0.1;
	/** Someone this far away takes twice as long to notice. */
	constexpr float NoticeDistanceCm = 15000.f;
	/** Without a new sign of someone, it stops looking for them. */
	constexpr double RememberSeconds = 10.0;
	/** A shot heard gives the shooter's direction and distance away by about this fraction. */
	constexpr float HearingError = 0.08f;

	/** The view has settled on where a sweep starts when it's this close, as a fraction of the sweep. */
	constexpr float SettledFraction = 0.35f;
	/** Turning at someone further round than this, it doesn't look through the scope. */
	constexpr float MaxScopedTurnDegrees = 20.f;
	constexpr double ZoomKeyInterval = 0.15;

	/** Close enough to throw a grenade at, and far enough not to be hurt by it much. */
	constexpr float MinThrowCm = 900.f;
	constexpr float MaxThrowCm = 2800.f;
	/** Before throwing, to turn the view. */
	constexpr double ThrowTurnSeconds = 0.35;
	constexpr double ThrowInterval = 5.0;

	/** Far enough not to be caught in its own rocket's explosion, and near enough that it can't be dodged for long. */
	constexpr float MinRocketCm = 750.f;
	constexpr float MaxRocketCm = 4500.f;
	/** Once the launcher is out, it stays out for someone this much nearer or further than that. */
	constexpr float RocketSlackCm = 150.f;
	/** The view has to settle this near the aim to fire one. */
	constexpr float RocketAimDegrees = 2.5f;
	/** A rocket that will pass this near, and within this time, is worth dodging. */
	constexpr double DodgeMissCm = 450.0;
	constexpr double DodgeSeconds = 1.2;
	/** It goes further out of its way for a launcher than for a grenade. */
	constexpr float FetchLauncherDistanceCm = 7000.f;

	/** A teammate this near the line of a shot is in the way of it, and one this near where a rocket or grenade goes too close. */
	constexpr double TeammateClearanceCm = 90.0;
	constexpr float TeammateBlastCm = 700.f;

	/** The aim is near enough to press the melee key. */
	constexpr float MeleeAimDegrees = 8.f;
	/** This close it goes for a melee instead of backing off. */
	constexpr float ChargeCm = 600.f;

	/** It closes in on a target further away than the second, and backs off from one nearer than the first. */
	constexpr float NearCm = 1200.f;
	constexpr float FarCm = 9000.f;
	/** Goes for cover below the first shield fraction, and comes out above the second. */
	constexpr float HurtShield = 0.35f;
	constexpr float HealedShield = 0.95f;
	constexpr float CoverRadiusCm = 2500.f;
	constexpr float PatrolRadiusCm = 3500.f;
	constexpr float FetchDistanceCm = 4000.f;

	/** Between decisions about where to go. */
	constexpr double ErrandInterval = 0.4;

	/** Reached a point on the path. */
	constexpr float ArriveCm = 45.f;

	/** This far below its path, a bot has fallen off it. */
	constexpr double OffPathCm = 150.0;
	constexpr float StepCm = 150.f;
	constexpr float StuckSpeed = 60.f;
	/** Beyond where its momentum would carry it, this much more ground has to be safe. */
	constexpr double DriftMarginCm = 30.0;
	constexpr double ProgressCm = 20.0;
	/** Stuck, it steps back for a moment, then takes a run at whatever it is and jumps. */
	constexpr float StepBackAfterSeconds = 0.4f;
	constexpr float RunUpAfterSeconds = 0.75f;
	constexpr float JumpAfterSeconds = 0.95f;
	constexpr float GiveUpAfterSeconds = 2.2f;

	/** With either gun. */
	double LastShotOf(const ASweepSnipeCharacter& Player)
	{
		return FMath::Max(Player.GetRifle()->GetLastServerFireTime(), Player.GetLauncher()->GetLastServerFireTime());
	}

	/** Bell-shaped, mostly within Size either way and never past three times that. */
	float BellRandom(FRandomStream& Random, float Size)
	{
		const float Radius = FMath::Sqrt(-2.f * FMath::Loge(FMath::Max(Random.FRand(), UE_KINDA_SMALL_NUMBER)));
		return Size * FMath::Clamp(Radius * FMath::Cos(UE_TWO_PI * Random.FRand()), -3.f, 3.f);
	}
}

const TCHAR* ASweepSnipeBotController::ErrandName(EErrand Errand)
{
	switch (Errand)
	{
	case EErrand::Patrol: return TEXT("patrol");
	case EErrand::Investigate: return TEXT("investigate");
	case EErrand::TakeCover: return TEXT("take cover");
	case EErrand::FetchGrenade: return TEXT("fetch a grenade");
	case EErrand::FetchLauncher: return TEXT("fetch the launcher");
	default: return TEXT("nothing");
	}
}

ASweepSnipeBotController::ASweepSnipeBotController()
{
	bWantsPlayerState = true;
	Random.GenerateNewSeed();
	Skill = USweepSnipeMatchSettings::Get().GetBotSkill(Difficulty);
}

void ASweepSnipeBotController::SetDifficulty(EBotDifficulty InDifficulty)
{
	Difficulty = InDifficulty;
	Skill = USweepSnipeMatchSettings::Get().GetBotSkill(Difficulty);
}

ASweepSnipeCharacter* ASweepSnipeBotController::GetLivingCharacter() const
{
	ASweepSnipeCharacter* Me = Cast<ASweepSnipeCharacter>(GetPawn());
	return Me && !Me->GetVitals()->IsDead() ? Me : nullptr;
}

FVector ASweepSnipeBotController::GetFeet() const
{
	const ASweepSnipeCharacter* Me = Cast<ASweepSnipeCharacter>(GetPawn());
	return Me ? Me->GetActorLocation() - FVector(0.0, 0.0, Me->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()) : FVector::ZeroVector;
}

UBotNavigationSubsystem* ASweepSnipeBotController::GetNavigation() const
{
	return GetWorld()->GetSubsystem<UBotNavigationSubsystem>();
}

void ASweepSnipeBotController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	ForgetEverything(); // A new life, and maybe a new match.
}

void ASweepSnipeBotController::ForgetEverything()
{
	const double Now = GetWorld()->GetTimeSeconds();
	Contacts.Reset();
	TrackedPlayer.Reset();
	Track.Reset();
	Sweep.Reset();
	bHasGoal = false;
	ThrowAimUntil = -1.0;
	MeleeRangeSince = -1.0;
	NextThrowTime = Now + Random.FRandRange(1.f, float(ThrowInterval));
	Errand = EErrand::None;
	Path.Reset();
	WalkDirection = FVector::ZeroVector;
	StuckSeconds = 0.f;
	StartAiming(0.0);
}

void ASweepSnipeBotController::Tick(float DeltaSeconds)
{
	if (GetLivingCharacter())
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now >= NextLookTime)
		{
			NextLookTime = Now + LookInterval;
			UpdateContacts();
		}
		UpdateMovement(ChooseTarget(), DeltaSeconds);
	}
	Super::Tick(DeltaSeconds); // Aims, in UpdateControlRotation.
}

// ---------------------------------------------------------------------------------------------------------------------
// Senses

bool ASweepSnipeBotController::HasClearView(const FVector& From, const FVector& To, const AActor* Target) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SweepSnipeBotView), /*bTraceComplex*/ true, GetPawn());
	Params.AddIgnoredActor(Target);
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	return !GetWorld()->LineTraceTestByObjectType(From, To, Objects, Params) && !AStickyGrenade::IsSmokeBetween(*GetWorld(), From, To);
}

void ASweepSnipeBotController::UpdateContacts()
{
	const ASweepSnipeCharacter* Me = GetLivingCharacter();
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector Eye = Me->GetPawnViewLocation();
	const FVector Looking = GetControlRotation().Vector();
	const double MinDot = FMath::Cos(FMath::DegreesToRadians(0.5 * Me->GetHeldGun()->GetFieldOfView()));

	Contacts.RemoveAll([](const FContact& Contact) { return !Contact.Who.IsValid() || Contact.Who->GetVitals()->IsDead(); });
	for (TActorIterator<ASweepSnipeCharacter> It(GetWorld()); It; ++It)
	{
		ASweepSnipeCharacter* Other = *It;
		if (Other == Me || Other->GetVitals()->IsDead() || ASweepSnipePlayerState::AreTeammates(Me, Other))
		{
			continue;
		}
		FContact* Contact = Contacts.FindByPredicate([Other](const FContact& Known) { return Known.Who == Other; });
		if (!Contact)
		{
			Contact = &Contacts.AddDefaulted_GetRef();
			Contact->Who = Other;
			Contact->LastShotHeard = LastShotOf(*Other); // Before it was listening.
		}

		const FVector Head = Other->GetHeadCenter();
		const FVector Body = Other->GetActorLocation();
		const float Distance = float(FVector::Dist(Eye, Body));
		const bool bInFront = FVector::DotProduct((Head - Eye).GetSafeNormal(), Looking) >= MinDot;
		Contact->bHeadInView = bInFront && HasClearView(Eye, Head, Other);
		if (Contact->bHeadInView || (bInFront && HasClearView(Eye, Body, Other)))
		{
			if (Contact->InViewSince < 0.0)
			{
				Contact->InViewSince = Now;
			}
			// Someone it was already after is quicker to spot again.
			const bool bExpected = Contact->Time >= 0.0 && Now - Contact->Time < 2.0;
			const float Notice = Skill.ReactionSeconds * (1.f + Distance / NoticeDistanceCm) * (bExpected ? 0.5f : 1.f);
			if (!Contact->bSeen && Now - Contact->InViewSince >= Notice)
			{
				Contact->bSeen = true;
				UE_LOG(LogSweepSnipeBot, Verbose, TEXT("%s sees %s at %.0f m"), *GetNameSafe(PlayerState), *Other->GetName(), Distance / 100.f);
			}
		}
		else
		{
			Contact->InViewSince = -1.0;
			Contact->bSeen = false;
		}

		if (Contact->bSeen)
		{
			Contact->Location = Body;
			Contact->Time = Now;
		}

		const double Shot = LastShotOf(*Other);
		if (Shot > Contact->LastShotHeard)
		{
			Contact->LastShotHeard = Shot;
			if (!Contact->bSeen)
			{
				const float Error = Distance * HearingError;
				Contact->Location = Body + FVector(Random.FRandRange(-Error, Error), Random.FRandRange(-Error, Error), 0.0);
				Contact->Time = Now;
			}
		}
	}
}

bool ASweepSnipeBotController::WouldHitTeammate(const FVector& To, float BlastCm) const
{
	const ASweepSnipeCharacter* Me = GetLivingCharacter();
	const FVector Eye = Me->GetPawnViewLocation();
	for (TActorIterator<ASweepSnipeCharacter> It(GetWorld()); It; ++It)
	{
		if (It->GetVitals()->IsDead() || !ASweepSnipePlayerState::AreTeammates(Me, *It))
		{
			continue;
		}
		const FVector Middle = It->GetActorLocation();
		const FVector Up(0.0, 0.0, It->GetSimpleCollisionHalfHeight());
		FVector OnShot, OnBody;
		FMath::SegmentDistToSegmentSafe(Eye, To, Middle - Up, Middle + Up, OnShot, OnBody);
		if (FVector::Dist(OnShot, OnBody) < TeammateClearanceCm || FVector::Dist(To, Middle) < BlastCm)
		{
			return true;
		}
	}
	return false;
}

const ASweepSnipeBotController::FContact* ASweepSnipeBotController::ChooseTarget() const
{
	// Whoever it sees, the nearest first; else whoever it last had a sign of.
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector Here = GetFeet();
	const FContact* Best = nullptr;
	for (const FContact& Contact : Contacts)
	{
		if (!Contact.Who.IsValid() || Contact.Who->GetVitals()->IsDead() || Contact.Time < 0.0 || Now - Contact.Time > RememberSeconds)
		{
			continue;
		}
		const bool bBetter = !Best || (Contact.bSeen != Best->bSeen ? Contact.bSeen
			: Contact.bSeen ? FVector::DistSquared(Here, Contact.Location) < FVector::DistSquared(Here, Best->Location)
			: Contact.Time > Best->Time);
		if (bBetter)
		{
			Best = &Contact;
		}
	}
	return Best;
}

// ---------------------------------------------------------------------------------------------------------------------
// Hands

void ASweepSnipeBotController::StartAiming(double Delay)
{
	Sweep.Reset();
	bPressed = false;
	AimError = FVector2D(BellRandom(Random, Skill.AimErrorDegrees), BellRandom(Random, Skill.AimErrorDegrees));
	SweepSide = Random.FRand() < 0.5f ? -1.f : 1.f;
	SteadyTime = GetWorld()->GetTimeSeconds() + Delay + Skill.AimSeconds * Random.FRandRange(0.6f, 1.4f);
}

bool ASweepSnipeBotController::IsInMeleeRange(const FContact& Target) const
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	return Target.bSeen && FVector::Dist(GetLivingCharacter()->GetPawnViewLocation(), Target.Location) <= Settings.WuToCm(Settings.MeleeLungeRangeWU);
}

FVector ASweepSnipeBotController::AimPoint(const FContact& Target) const
{
	return bTrackingHead ? Target.Who->GetHeadCenter() : Target.Who->GetActorLocation();
}

void ASweepSnipeBotController::UpdateControlRotation(float DeltaSeconds, bool bUpdatePawn)
{
	ASweepSnipeCharacter* Me = GetLivingCharacter();
	if (!Me)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector Eye = Me->GetPawnViewLocation();
	const FRotator From = GetControlRotation(); // Recoil included.
	const FContact* Target = ChooseTarget();
	UpdateWeapon(Target);

	FRotator NewGoal;
	bool bSweeping = false;
	if (Now < ThrowAimUntil)
	{
		NewGoal = ThrowAim;
	}
	else if (MeleeRangeSince >= 0.0)
	{
		// It can't miss by much from here, so there's no more to it than turning.
		NewGoal = (Track.Predict(Now, Skill.TrackingLagSeconds) - Eye).Rotation();
		if (Now - MeleeRangeSince >= Skill.MeleeReactionSeconds && Me->GetMelee()->IsReady() && Bots::AngleBetween(From, NewGoal) < MeleeAimDegrees)
		{
			Me->GetMelee()->PressMelee();
			UE_LOG(LogSweepSnipeBot, Verbose, TEXT("%s swings at %s"), *GetNameSafe(PlayerState), *GetNameSafe(Target->Who.Get()));
		}
	}
	else if (Target && Target->bSeen && Me->GetWeaponSlots()->GetHeld() == EHeldWeapon::Launcher)
	{
		// No sweep: a rocket goes where the reticle is, and only has to land near them.
		NewGoal = Bots::OffsetAim((RocketAimPoint(*Target) - Eye).GetSafeNormal(), float(AimError.X), float(AimError.Y));
		if (Now >= SteadyTime && Me->GetLauncher()->IsReadyToFire() && Bots::AngleBetween(From, NewGoal) < RocketAimDegrees
			&& FVector::Dist(Eye, Target->Location) >= MinRocketCm - RocketSlackCm && !WouldHitTeammate(Target->Location, TeammateBlastCm))
		{
			Me->GetLauncher()->PressTrigger();
			UE_LOG(LogSweepSnipeBot, Verbose, TEXT("%s fires a rocket at %s, %.0f m"), *GetNameSafe(PlayerState), *GetNameSafe(Target->Who.Get()), FVector::Dist(Eye, Target->Location) / 100.0);
			StartAiming(0.0);
		}
	}
	else if (Target && Target->bSeen)
	{
		const float Magnification = Me->GetRifle()->GetMagnification();
		const FVector Direction = (Track.Predict(Now, Skill.TrackingLagSeconds) - Eye).GetSafeNormal();
		const float DegreesPerTick = Skill.SweepDegrees / Magnification;
		const FVector2D Error = AimError / Magnification;
		if (Sweep)
		{
			NewGoal = Bots::OffsetAim(Direction, Sweep->OffsetAt(Now) + float(Error.X), float(Error.Y));
			bSweeping = true;
		}
		else
		{
			// Beside the target, ready to sweep across. The errors only show in the shot.
			const Bots::FSweepPlan Plan = Bots::FSweepPlan::Make(Now, GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>()->GetTickSeconds(),
				DegreesPerTick, SweepSide, BellRandom(Random, Skill.TimingErrorSeconds));
			NewGoal = Bots::OffsetAim(Direction, Plan.StartOffset() + float(Error.X), float(Error.Y));
			const bool bZoomed = Me->GetRifle()->GetZoomIndex() == Bots::ZoomFor(float(FVector::Dist(Eye, Target->Location)), USweepSnipeSettings::Get().ZoomLevels.Num());
			if (bZoomed && Now >= SteadyTime && !WouldHitTeammate(Target->Location) && Me->GetRifle()->IsReadyToFire() && Bots::AngleBetween(From, NewGoal) < Plan.HalfWidth * SettledFraction)
			{
				Sweep = Plan;
				bPressed = false;
			}
		}
	}
	else
	{
		// Watch where they were, or look where it's going, glancing about.
		if (Now >= NextGlanceTime)
		{
			NextGlanceTime = Now + Random.FRandRange(0.8f, 2.2f);
			GlanceYaw = Random.FRandRange(-45.f, 45.f);
		}
		if (Target)
		{
			NewGoal = (Target->Location + FVector(0.0, 0.0, Me->BaseEyeHeight) - Eye).Rotation();
			NewGoal.Yaw += GlanceYaw * 0.3;
		}
		else
		{
			NewGoal = WalkDirection.IsNearlyZero() ? FRotator(0.0, From.Yaw, 0.0) : FRotator(0.0, WalkDirection.Rotation().Yaw + GlanceYaw, 0.0);
		}
	}

	// A sweep is the hand moving at its own speed; everything else is turning toward something.
	const bool bSameGoal = bHasGoal && Bots::AngleBetween(Goal, NewGoal) < 5.f;
	const FRotator NewRotation = Bots::TurnToward(From, bSameGoal ? Goal : NewGoal, NewGoal, Skill.TurnDegreesPerSecond, DeltaSeconds);
	Goal = NewGoal;
	bHasGoal = true;
	SetControlRotation(NewRotation);
	if (bUpdatePawn)
	{
		Me->FaceRotation(NewRotation, DeltaSeconds);
	}

	if (bSweeping)
	{
		const USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>();
		if (!bPressed && Sweep->ShouldPress(Sim->GetTickIndex()) && Target && WouldHitTeammate(Target->Location))
		{
			StartAiming(0.0); // Someone stepped in between.
		}
		else if (!bPressed && Sweep->ShouldPress(Sim->GetTickIndex()))
		{
			bPressed = true;
			Me->GetRifle()->PressTrigger();
			UE_LOG(LogSweepSnipeBot, Verbose, TEXT("%s shoots at %s, %.0f m, zoom %d, error %s"), *GetNameSafe(PlayerState), *GetNameSafe(Target->Who.Get()),
				FVector::Dist(Eye, Target->Location) / 100.0, Me->GetRifle()->GetZoomIndex(), *AimError.ToString());
		}
		if (bPressed && Sweep->IsOver(Now))
		{
			StartAiming(0.0);
		}
	}
}

void ASweepSnipeBotController::UpdateWeapon(const FContact* Target)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	ASweepSnipeCharacter* Me = GetLivingCharacter();
	UGunComponent* Gun = Me->GetHeldGun();
	UGrenadeComponent* Grenades = Me->GetGrenades();
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bSeen = Target && Target->bSeen;

	// Follow whoever it's shooting at. The head if it can be seen, else what can.
	if (!bSeen)
	{
		if (TrackedPlayer.IsValid())
		{
			TrackedPlayer.Reset();
			StartAiming(0.0);
		}
	}
	else
	{
		if (TrackedPlayer != Target->Who || (bTrackingHead != Target->bHeadInView && !Sweep))
		{
			TrackedPlayer = Target->Who;
			bTrackingHead = Target->bHeadInView;
			Track.Reset();
			StartAiming(0.0);
		}
		Track.Add(Now, AimPoint(*Target));
	}

	if (Now < ThrowAimUntil || Grenades->IsThrowing())
	{
		// The key is pressed once the view has turned, and the aim held until the grenade has left.
		if (!Grenades->IsThrowing() && Now >= ThrowAimUntil - Settings.GrenadeReleaseSeconds - 0.1)
		{
			Grenades->PressThrow();
		}
		MeleeRangeSince = -1.0;
		return;
	}
	if (!Sweep && bSeen && IsInMeleeRange(*Target))
	{
		// A reload under way is given up for it, as anyone's would be.
		MeleeRangeSince = MeleeRangeSince >= 0.0 ? MeleeRangeSince : Now;
		return;
	}
	MeleeRangeSince = -1.0;
	if (Sweep || Me->GetMelee()->IsAttacking() || Me->GetWeaponSlots()->IsSwitching())
	{
		return;
	}

	// A reload is given up only for a fight the other gun is better in.
	const bool bLauncherHeld = Me->GetWeaponSlots()->GetHeld() == EHeldWeapon::Launcher;
	if (WantsLauncher(Target) != bLauncherHeld && (bSeen || !Gun->IsReloading()))
	{
		Me->GetWeaponSlots()->PressSwitch();
		StartAiming(Settings.WeaponSwitchSeconds);
		return;
	}
	if (Gun->IsReloading())
	{
		return;
	}

	// Reload when it has to, or gets the chance.
	const int32 Rounds = Gun->GetMagazineAmmo();
	if (Gun->GetReserveAmmo() > 0 && (Rounds == 0 || (Rounds <= Gun->GetStats().MagazineSize / 2 && !bSeen)))
	{
		Gun->RequestReload();
		return;
	}

	if (Target && Now >= NextThrowTime)
	{
		NextThrowTime = Now + ThrowInterval * Random.FRandRange(0.6f, 1.4f);
		if (Random.FRand() < Skill.GrenadeChance && ThrowGrenadeAt(*Target))
		{
			return;
		}
	}

	int32 Zoom = 0;
	if (bSeen && !bLauncherHeld) // Whose range is too short to need it.
	{
		const FVector Eye = Me->GetPawnViewLocation();
		const FRotator Toward = (Target->Location - Eye).Rotation();
		const bool bFacing = Gun->IsScoped() || Bots::AngleBetween(GetControlRotation(), Toward) < MaxScopedTurnDegrees;
		Zoom = bFacing ? Bots::ZoomFor(float(FVector::Dist(Eye, Target->Location)), Settings.ZoomLevels.Num()) : 0;
	}
	if (Zoom != Gun->GetZoomIndex() && Now >= NextZoomTime)
	{
		NextZoomTime = Now + ZoomKeyInterval;
		Gun->CycleZoom();
	}
}

bool ASweepSnipeBotController::WantsLauncher(const FContact* Target) const
{
	const ASweepSnipeCharacter* Me = GetLivingCharacter();
	if (!Me->GetLauncher()->IsCarried() || Me->GetLauncher()->GetRockets() == 0)
	{
		return false;
	}
	const bool bHeld = Me->GetWeaponSlots()->GetHeld() == EHeldWeapon::Launcher;
	if (!Target)
	{
		return bHeld;
	}
	// Someone just out of sight, too: they're likely to come round a corner.
	const float Distance = float(FVector::Dist(Me->GetPawnViewLocation(), Target->Location));
	const float Slack = bHeld ? RocketSlackCm : 0.f;
	return Distance >= MinRocketCm - Slack && Distance <= MaxRocketCm + Slack;
}

FVector ASweepSnipeBotController::RocketAimPoint(const FContact& Target) const
{
	// Where they'll be once it gets there, going by how they seem to move.
	const Rockets::FRocketParams Params = Rockets::FRocketParams::FromSettings(USweepSnipeSettings::Get());
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector Eye = GetLivingCharacter()->GetPawnViewLocation();
	const double Height = bTrackingHead ? Target.Who->GetHeadCenter().Z - Target.Who->GetActorLocation().Z : 0.0;
	const FVector Middle = Track.Predict(Now, Skill.TrackingLagSeconds) - FVector(0.0, 0.0, Height);
	const FVector Velocity = (Track.Predict(Now + 0.1, Skill.TrackingLagSeconds + 0.1f) - Track.Predict(Now, Skill.TrackingLagSeconds)) / 0.1;
	FVector There = Middle;
	double Seconds = 0.0;
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		Seconds = Rockets::FlightSeconds(float(FVector::Dist(Eye, There)), Params);
		There = Middle + FVector(Velocity.X, Velocity.Y, 0.0) * Seconds;
	}
	There.Z += 0.5 * Params.Gravity * Seconds * Seconds;

	// The ground by them catches a near miss, unless it's hidden.
	const FVector Feet = There - FVector(0.0, 0.0, Target.Who->GetSimpleCollisionHalfHeight() - 15.0);
	return HasClearView(Eye, Feet, Target.Who.Get()) ? Feet : There;
}

bool ASweepSnipeBotController::ThrowGrenadeAt(const FContact& Target)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const ASweepSnipeCharacter* Me = GetLivingCharacter();
	if (Me->GetGrenades()->GetCount() <= 0 || WouldHitTeammate(Target.Location, TeammateBlastCm) || !ASweepSnipeGameState::IsCombatAllowed(GetWorld()))
	{
		return false;
	}
	const FVector Offset = Target.Location - Me->GetPawnViewLocation();
	const float Distance = float(Offset.Size2D());
	float Pitch = 0.f;
	if (Distance < MinThrowCm || Distance > MaxThrowCm
		|| !Bots::LaunchPitch(Distance, float(Offset.Z), Settings.WuToCm(Settings.GrenadeThrowSpeedWU), Settings.GrenadeGravity, Pitch))
	{
		return false;
	}
	ThrowAim = FRotator(Pitch - Settings.GrenadeThrowPitchDegrees + BellRandom(Random, Skill.AimErrorDegrees), Offset.Rotation().Yaw + BellRandom(Random, Skill.AimErrorDegrees), 0.0);
	ThrowAimUntil = GetWorld()->GetTimeSeconds() + ThrowTurnSeconds + Settings.GrenadeReleaseSeconds + 0.1;
	StartAiming(ThrowTurnSeconds);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Feet

void ASweepSnipeBotController::UpdateMovement(const FContact* Target, float DeltaSeconds)
{
	ASweepSnipeCharacter* Me = GetLivingCharacter();
	ChooseErrand(Target);

	FVector Direction;
	bool bCrouch = false;
	if (DodgeRocket(Direction) || FleeGrenade(Direction))
	{
		Errand = EErrand::None;
	}
	else if (Errand != EErrand::None)
	{
		Direction = FollowPath();
		if (StuckSeconds >= StepBackAfterSeconds && StuckSeconds < RunUpAfterSeconds)
		{
			Direction *= -1.0;
		}
		if (Direction.IsNearlyZero())
		{
			// Arrived. Behind cover it stays down until it has healed.
			bCrouch = Errand == EErrand::TakeCover;
			if (Errand == EErrand::Investigate && Target)
			{
				// Nobody here after all.
				Contacts.FindByPredicate([Target](const FContact& Contact) { return Contact.Who == Target->Who; })->Time = -1.0;
			}
			Errand = bCrouch ? Errand : EErrand::None;
		}
	}
	else if (Target && Target->bSeen)
	{
		Direction = Strafe(*Target);
		bCrouch = bStrafeCrouched;
	}

	if (bCrouch != bool(Me->bIsCrouched))
	{
		bCrouch ? Me->Crouch() : Me->UnCrouch();
	}
	WalkDirection = Direction;
	if (!Direction.IsNearlyZero())
	{
		Me->AddMovementInput(ShedDrift(Direction));
	}
	NoticeBeingStuck(!Direction.IsNearlyZero(), DeltaSeconds);
}

FVector ASweepSnipeBotController::ShedDrift(const FVector& Direction) const
{
	const USweepSnipeMovementComponent* Movement = Cast<USweepSnipeMovementComponent>(GetLivingCharacter()->GetCharacterMovement());
	if (!Movement || !Movement->IsMovingOnGround())
	{
		return Direction;
	}
	const FVector Velocity(Movement->Velocity.X, Movement->Velocity.Y, 0.0);
	const double Along = FMath::Max(FVector::DotProduct(Velocity, Direction), 0.0);
	const FVector Drift = Velocity - Direction * Along;
	const double Speed = Drift.Size();
	if (Speed < StuckSpeed || GetNavigation()->CanWalkStraight(GetFeet(), GetFeet() + Drift / Speed * (Movement->GetStoppingDistance(float(Speed)) + DriftMarginCm)))
	{
		return Direction;
	}
	// Keeping the speed it has that way, all of the acceleration goes into losing the rest.
	return Direction * FMath::Min(Along / FMath::Max(Movement->GetMaxSpeed(), 1.f), 1.0);
}

bool ASweepSnipeBotController::FleeGrenade(FVector& OutDirection) const
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const double Reach = 0.7 * Settings.WuToCm(Settings.GrenadeDamageRadiusWU);
	const FVector Here = GetFeet();
	for (TActorIterator<AStickyGrenade> It(GetWorld()); It; ++It)
	{
		const FVector Away = Here - It->GetSimPosition();
		if (It->GetPhase() == EGrenadePhase::Exploded || It->GetStuckTarget() == GetPawn() || Away.SizeSquared() > FMath::Square(Reach)
			|| (It->GetPhase() == EGrenadePhase::Flying && It->GetInstigator() == GetPawn()))
		{
			continue;
		}
		// Straight away from it, or as near to that as there's room for.
		const FVector Straight = Away.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
		for (const float Turn : { 0.f, 45.f, -45.f, 90.f, -90.f })
		{
			OutDirection = Straight.RotateAngleAxis(Turn, FVector::UpVector);
			if (GetNavigation()->CanWalkStraight(Here, Here + OutDirection * 2.f * StepCm))
			{
				return true;
			}
		}
	}
	return false;
}

bool ASweepSnipeBotController::DodgeRocket(FVector& OutDirection) const
{
	const ASweepSnipeCharacter* Me = GetLivingCharacter();
	const FVector Middle = Me->GetActorLocation();
	const FVector Eye = Me->GetPawnViewLocation();
	const double MinDot = FMath::Cos(FMath::DegreesToRadians(0.5 * Me->GetHeldGun()->GetFieldOfView()));
	for (TActorIterator<ARocket> It(GetWorld()); It; ++It)
	{
		const FVector Toward = Middle - It->GetSimPosition();
		const FVector Flight = It->GetSimVelocity().GetSafeNormal();
		const double Ahead = FVector::DotProduct(Toward, Flight);
		const FVector Miss = Toward - Flight * Ahead;
		if (It->HasExploded() || It->GetInstigator() == Me || Ahead <= 0.0 || Ahead > It->GetSimVelocity().Size() * DodgeSeconds || Miss.Size() > DodgeMissCm
			|| FVector::DotProduct((It->GetSimPosition() - Eye).GetSafeNormal(), GetControlRotation().Vector()) < MinDot || !HasClearView(Eye, It->GetSimPosition(), nullptr))
		{
			continue;
		}
		// To whichever side of its path it's already on.
		const FVector Side = Miss.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::CrossProduct(FVector::UpVector, Flight).GetSafeNormal2D());
		for (const double Sign : { 1.0, -1.0 })
		{
			OutDirection = Side * Sign;
			if (GetNavigation()->CanWalkStraight(GetFeet(), GetFeet() + OutDirection * 2.f * StepCm))
			{
				return true;
			}
		}
	}
	return false;
}

FVector ASweepSnipeBotController::Strafe(const FContact& Target)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector Here = GetFeet();
	const FVector Toward = (Target.Location - Here).GetSafeNormal2D();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Toward);
	if (Now >= NextStrafeTime)
	{
		NextStrafeTime = Now + Random.FRandRange(0.35f, 1.3f);
		StrafeSide = Random.FRand() < 0.65f ? -StrafeSide : StrafeSide;
		bStrafeCrouched = Random.FRand() < 0.15f;
		if (Random.FRand() < 0.06f)
		{
			GetLivingCharacter()->Jump();
		}
	}
	const float Distance = float(FVector::Dist2D(Target.Location, Here));
	const bool bLauncherHeld = GetLivingCharacter()->GetWeaponSlots()->GetHeld() == EHeldWeapon::Launcher;
	const FVector Along = Toward * (Distance > (bLauncherHeld ? 0.6f * MaxRocketCm : FarCm) ? 0.7 : Distance < ChargeCm ? 1.5 : Distance < NearCm ? -0.7 : 0.0);
	for (int32 Try = 0; Try < 2; ++Try)
	{
		for (const FVector& Direction : { (Right * StrafeSide + Along).GetSafeNormal(), Right * StrafeSide })
		{
			if (GetNavigation()->CanWalkStraight(Here, Here + Direction * StepCm))
			{
				return Direction;
			}
		}
		StrafeSide = -StrafeSide;
	}
	return FVector::ZeroVector;
}

void ASweepSnipeBotController::ChooseErrand(const FContact* Target)
{
	const ASweepSnipeCharacter* Me = GetLivingCharacter();
	const double Now = GetWorld()->GetTimeSeconds();
	const float Shield = Me->GetVitals()->GetShieldFraction();
	const bool bSeen = Target && Target->bSeen;

	if (Errand == EErrand::TakeCover && Shield < HealedShield && Now < ErrandEndTime)
	{
		return;
	}
	if (Target && Shield < HurtShield && Errand != EErrand::TakeCover && Now >= ErrandEndTime)
	{
		FVector Cover;
		if (FindCover(Target->Location, Cover) && StartErrand(EErrand::TakeCover, Cover))
		{
			ErrandEndTime = Now + 9.0; // The shield takes 5 s to start recharging and 2 to do it.
			return;
		}
		ErrandEndTime = Now + 1.0; // Nowhere to go. Fight on, and look again later.
	}
	if (bSeen)
	{
		Errand = EErrand::None; // Stand and fight.
		return;
	}
	if (Now < NextErrandTime)
	{
		return;
	}
	if (Target)
	{
		if (Errand != EErrand::Investigate || Path.IsEmpty() || FVector::DistSquared(Path.Last(), Target->Location) > FMath::Square(600.0))
		{
			StartErrand(EErrand::Investigate, Target->Location);
		}
		return;
	}
	if (Errand == EErrand::Patrol || Errand == EErrand::FetchGrenade || Errand == EErrand::FetchLauncher)
	{
		return;
	}

	// A launcher first, if it has none, then a grenade.
	const auto Fetch = [this, Me](UClass* Class, float Range, EErrand FetchErrand)
	{
		const AItemPickup* Nearest = nullptr;
		double NearestSquared = FMath::Square(Range);
		for (TActorIterator<AItemPickup> It(GetWorld(), Class); It; ++It)
		{
			const double DistanceSquared = FVector::DistSquared(It->GetActorLocation(), Me->GetActorLocation());
			if (It->IsAvailable() && It->CanTake(*Me) && DistanceSquared < NearestSquared)
			{
				Nearest = *It;
				NearestSquared = DistanceSquared;
			}
		}
		return Nearest && StartErrand(FetchErrand, Nearest->GetActorLocation());
	};
	if ((!Me->GetLauncher()->IsCarried() && Fetch(ALauncherPickup::StaticClass(), FetchLauncherDistanceCm, EErrand::FetchLauncher))
		|| Fetch(AGrenadePickup::StaticClass(), FetchDistanceCm, EErrand::FetchGrenade))
	{
		return;
	}

	// Opponents come from where players start, so look around one of the starts that isn't here.
	TArray<FVector> Places;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		if (FVector::DistSquared2D(It->GetActorLocation(), Me->GetActorLocation()) > FMath::Square(PatrolRadiusCm))
		{
			Places.Add(It->GetActorLocation());
		}
	}
	Places.Add(Me->GetActorLocation());
	FVector Destination;
	const FVector& Place = Places[Places.Num() > 1 && Random.FRand() < 0.8f ? Random.RandHelper(Places.Num() - 1) : Places.Num() - 1];
	if (GetNavigation()->RandomPoint(Place, PatrolRadiusCm, Destination))
	{
		StartErrand(EErrand::Patrol, Destination);
	}
}

bool ASweepSnipeBotController::StartErrand(EErrand NewErrand, const FVector& Destination)
{
	// Not every frame: finding that there's no way takes the longest.
	NextErrandTime = GetWorld()->GetTimeSeconds() + ErrandInterval;
	const bool bFound = GetNavigation()->FindPath(GetFeet(), Destination, Path);
	UE_LOG(LogSweepSnipeBot, VeryVerbose, TEXT("%s: %s from %s to %s, %s"), *GetNameSafe(PlayerState), ErrandName(NewErrand), *GetFeet().ToCompactString(),
		*Destination.ToCompactString(), bFound ? *FString::Printf(TEXT("%d points"), Path.Num()) : TEXT("no way"));
	if (!bFound)
	{
		if (GetNavigation()->IsWalkable(GetFeet()))
		{
			Errand = EErrand::None;
			return false;
		}
		// On top of something that isn't ground, after a jump: get off it, whichever way.
		Path = { GetFeet(), GetFeet() + FRotator(0.0, Random.FRandRange(0.f, 360.f), 0.0).Vector() * 2.f * StepCm };
	}
	Errand = NewErrand;
	PathIndex = 1; // The first point is here.
	ProgressIndex = INDEX_NONE;
	return true;
}

bool ASweepSnipeBotController::FindCover(const FVector& From, FVector& OutPoint) const
{
	// The nearest of a few spots that whoever is over there can't see, even with it standing.
	const FVector Here = GetFeet();
	const FVector TheirEye = From + FVector(0.0, 0.0, GetLivingCharacter()->BaseEyeHeight);
	double NearestSquared = TNumericLimits<double>::Max();
	for (int32 Try = 0; Try < 16; ++Try)
	{
		FVector Point;
		if (!GetNavigation()->RandomPoint(Here, CoverRadiusCm, Point))
		{
			continue;
		}
		const double DistanceSquared = FVector::DistSquared(Point, Here);
		if (DistanceSquared < NearestSquared && !HasClearView(TheirEye, Point + FVector(0.0, 0.0, 170.0), nullptr) && !HasClearView(TheirEye, Point + FVector(0.0, 0.0, 90.0), nullptr))
		{
			NearestSquared = DistanceSquared;
			OutPoint = Point;
		}
	}
	return NearestSquared < TNumericLimits<double>::Max();
}

FVector ASweepSnipeBotController::FollowPath()
{
	const FVector Here = GetFeet();
	while (Path.IsValidIndex(PathIndex))
	{
		// A surge vent throws it from the edge, so that's where it has arrived.
		const ASurgeVent* Vent = ASurgeVent::FindAt(*GetWorld(), Path[PathIndex]);
		if (FVector::DistSquared2D(Path[PathIndex], Here) >= FMath::Square(Vent ? Vent->Radius : ArriveCm))
		{
			break;
		}
		++PathIndex;
	}
	if (Path.IsValidIndex(PathIndex) && GetLivingCharacter()->GetCharacterMovement()->IsMovingOnGround())
	{
		// It fell off its path, or a vent's throw missed: walking on toward what's now overhead leads nowhere, or off an edge.
		const FVector& From = Path[PathIndex - 1];
		const ASurgeVent* Vent = ASurgeVent::FindAt(*GetWorld(), From);
		const bool bThrown = Vent && FVector::DistSquared2D(From, Here) > FMath::Square(Vent->Radius);
		const double Lowest = bThrown ? Path[PathIndex].Z : FMath::Min(From.Z, Path[PathIndex].Z);
		if (Here.Z < Lowest - OffPathCm)
		{
			Errand = EErrand::None;
			Path.Reset();
		}
	}
	return Path.IsValidIndex(PathIndex) ? (Path[PathIndex] - Here).GetSafeNormal2D() : FVector::ZeroVector;
}

void ASweepSnipeBotController::NoticeBeingStuck(bool bWantsToMove, float DeltaSeconds)
{
	// Along a path it has to get nearer to the next point; sliding to and fro against something is stuck too.
	ASweepSnipeCharacter* Me = GetLivingCharacter();
	bool bProgress = !bWantsToMove;
	if (Errand != EErrand::None && Path.IsValidIndex(PathIndex))
	{
		const double Distance = FVector::Dist2D(Path[PathIndex], GetFeet());
		if (ProgressIndex != PathIndex || Distance < ProgressDistance - ProgressCm)
		{
			ProgressIndex = PathIndex;
			ProgressDistance = Distance;
			bProgress = true;
		}
	}
	else
	{
		bProgress |= Me->GetVelocity().Size2D() > StuckSpeed;
	}
	if (bProgress)
	{
		StuckSeconds = 0.f;
		return;
	}
	const float Before = StuckSeconds;
	StuckSeconds += DeltaSeconds;
	if (Before < JumpAfterSeconds && StuckSeconds >= JumpAfterSeconds)
	{
		Me->Jump();
	}
	if (StuckSeconds >= GiveUpAfterSeconds)
	{
		UE_LOG(LogSweepSnipeBot, Verbose, TEXT("%s is stuck at %s, on the way to %s (%s)"), *GetNameSafe(PlayerState), *GetFeet().ToCompactString(),
			Path.IsValidIndex(PathIndex) ? *Path[PathIndex].ToCompactString() : TEXT("nowhere"), ErrandName(Errand));
		StuckSeconds = 0.f;
		Errand = EErrand::None;
		Path.Reset();
	}
}

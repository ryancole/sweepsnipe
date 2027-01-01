// Copyright Epic Games, Inc. All Rights Reserved.

#include "AIController.h"
#include "Combat/RocketMath.h"
#include "Combat/SweepSnipeSimSubsystem.h"
#include "Combat/VitalsComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Effects/PlasmaSmokeMath.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#include "Player/LauncherAnimation.h"
#include "Player/SweepSnipeCharacter.h"
#include "Settings/SweepSnipeSettings.h"
#include "Tests/TestWorld.h"
#include "Weapons/GrenadeComponent.h"
#include "Weapons/LauncherPickup.h"
#include "Weapons/MeleeComponent.h"
#include "Weapons/Rocket.h"
#include "Weapons/RocketLauncherComponent.h"
#include "Weapons/SniperRifleComponent.h"
#include "Weapons/StickyGrenade.h"
#include "Weapons/WeaponSlotsComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SweepSnipe;
using namespace SweepSnipe::Ballistics;
using namespace SweepSnipe::Rockets;
using namespace SweepSnipeTests;

namespace SweepSnipeRocketTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr float Dt = 1.f / 30.f;

	bool NoWorld(const FVector&, const FVector&, FWorldHit&) { return false; }

	/** Someone with a controller, so their keys work. */
	ASweepSnipeCharacter* Player(FTestWorld& Test, const FVector& Feet, const FRotator& Aim)
	{
		ASweepSnipeCharacter* Character = Test.World->SpawnActor<ASweepSnipeCharacter>(Feet + FVector(0, 0, 91), FRotator(0.0, Aim.Yaw, 0.0));
		AAIController* Controller = Test.World->SpawnActor<AAIController>();
		Controller->Possess(Character);
		Controller->SetActorTickEnabled(false); // Or it levels the view.
		Controller->SetControlRotation(Aim);
		return Character;
	}

	/** With a launcher in the hands. */
	ASweepSnipeCharacter* Rocketeer(FTestWorld& Test, const FVector& Feet, const FRotator& Aim, int32 Rockets = 8)
	{
		ASweepSnipeCharacter* Character = Player(Test, Feet, Aim);
		Test.Run(0.3f);
		Character->GetLauncher()->PickUp(Rockets);
		Character->GetWeaponSlots()->PressSwitch();
		Test.Run(USweepSnipeSettings::Get().WeaponSwitchSeconds + 0.1f);
		return Character;
	}

	ARocket* FindRocket(const FTestWorld& Test)
	{
		for (TActorIterator<ARocket> It(Test.World); It; ++It)
		{
			if (!It->HasExploded())
			{
				return *It;
			}
		}
		return nullptr;
	}
}

using namespace SweepSnipeRocketTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeRocketFlightTest, "SweepSnipe.Rockets.Flight", TestFlags)
bool FSweepSnipeRocketFlightTest::RunTest(const FString& Parameters)
{
	const USweepSnipeSettings& Settings = *GetDefault<USweepSnipeSettings>();
	const FRocketParams Params = FRocketParams::FromSettings(Settings);
	FRocketBody Body;
	Body.Velocity = FVector(Params.StartSpeed, 0, 0);
	EStepEvent Event = EStepEvent::None;
	int32 Ticks = 0;
	double DropAt100 = 0.0;
	for (; Ticks < 900 && Event == EStepEvent::None; ++Ticks)
	{
		Event = Step(Body, Dt, Params, {}, NoWorld);
		if (Ticks == 0)
		{
			TestTrue(TEXT("Leaves slowly"), Settings.CmToWu(Body.Velocity.Size()) < 7.5f);
		}
		if (Body.Position.X < 10000.0)
		{
			DropAt100 = -Body.Position.Z;
		}
	}
	TestTrue(TEXT("Explodes at the end of its range"), Event == EStepEvent::Expired && FMath::IsNearlyEqual(Settings.CmToWu(Body.DistanceTravelled), 175.f, 0.1f));
	TestTrue(TEXT("Settles at its top speed"), FMath::IsNearlyEqual(Settings.CmToWu(Body.Velocity.Size()), 16.f, 0.5f));
	AddInfo(FString::Printf(TEXT("ROCKET drops %.0f cm in 100 m, flies %.1f s"), DropAt100, Ticks * Dt));
	TestTrue(TEXT("Drops a little"), DropAt100 > 50.0 && DropAt100 < 400.0);

	// The time bots lead by is the time it takes.
	for (const float Distance : { 1000.f, 3000.f, 9000.f })
	{
		FRocketBody Flown;
		Flown.Velocity = FVector(Params.StartSpeed, 0, 0);
		float Time = 0.f;
		while (Flown.DistanceTravelled < Distance)
		{
			Step(Flown, Dt, Params, {}, NoWorld);
			Time += Dt;
		}
		TestTrue(TEXT("Flight time"), FMath::Abs(FlightSeconds(Distance, Params) - Time) < 2.f * Dt);
	}

	// Damage: the brief's figures, and what they come to.
	TestEqual(TEXT("In the middle"), BlastAt(0.f, Params).Damage, 240.f);
	TestEqual(TEXT("At the edge"), BlastAt(Params.BlastRadius, Params).Damage, 80.f, 0.01f);
	TestEqual(TEXT("Beyond it"), BlastAt(Params.BlastRadius + 1.f, Params).Damage, 0.f);
	TestTrue(TEXT("Kills a full player 4 m away"), BlastAt(400.f, Params).Damage > Settings.MaxShield + Settings.MaxHealth);
	TestTrue(TEXT("But not at the edge"), BlastAt(Params.BlastRadius, Params).Damage < Settings.MaxShield + Settings.MaxHealth);

	// Knocked off course: away from it, and then it just falls.
	FRocketBody Knocked;
	Knocked.Position = FVector(0, 0, 200);
	Knocked.Velocity = FVector(Params.TopSpeed, 0, 0);
	FRocketBody Far = Knocked;
	TestFalse(TEXT("Not from too far away"), Knock(Far, FVector(0, 600, 200), 500.f, Params) || Far.bTumbling);
	TestTrue(TEXT("From close by"), Knock(Knocked, FVector(0, -100, 200), 500.f, Params) && Knocked.bTumbling && Knocked.Velocity.Y > 500.0);
	const double Before = Knocked.Velocity.Z;
	Step(Knocked, Dt, Params, {}, NoWorld);
	TestTrue(TEXT("Falls"), Knocked.Velocity.Z < Before - 30.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeRocketWorldTest, "SweepSnipe.Rockets.InWorld", TestFlags)
bool FSweepSnipeRocketWorldTest::RunTest(const FString& Parameters)
{
	{
		// Straight into someone: it takes its time, then kills through a full shield. Cover protects, and distance.
		FTestWorld Test;
		ASweepSnipeDummy* Target = Test.Dummy(FVector(2000, 0, 0));
		ASweepSnipeDummy* Covered = Test.Dummy(FVector(2000, -350, 0));
		ASweepSnipeDummy* Away = Test.Dummy(FVector(2000, 700, 0));
		Test.Box(FVector(2000, -200, 150), FVector(3, 0.2, 3));
		ASweepSnipeCharacter* Shooter = Rocketeer(Test, FVector::ZeroVector, FRotator(-1.5, 0, 0));
		Shooter->GetLauncher()->PressTrigger();
		Test.Run(0.2f);
		ARocket* Rocket = FindRocket(Test);
		if (!TestNotNull(TEXT("A rocket"), Rocket))
		{
			return false;
		}
		TestTrue(TEXT("In flight"), Rocket->GetSimPosition().X > 100.0 && Rocket->GetSimPosition().X < 1000.0);
		TestFalse(TEXT("Not there yet"), Target->FindComponentByClass<UVitalsComponent>()->IsDead());
		Test.Run(1.f);
		TestTrue(TEXT("Kills"), Target->FindComponentByClass<UVitalsComponent>()->IsDead());
		TestTrue(TEXT("The shooter hears of it"), Shooter->GetLauncher()->WasLastHitKill());
		TestEqual(TEXT("Cover protects"), Covered->FindComponentByClass<UVitalsComponent>()->GetShieldFraction(), 1.f);
		TestEqual(TEXT("So does distance"), Away->FindComponentByClass<UVitalsComponent>()->GetShieldFraction(), 1.f);
		TestEqual(TEXT("One rocket spent"), Shooter->GetLauncher()->GetRockets(), 7);
	}
	{
		// At the feet, a near miss: still a kill. And at a wall in front of the nose: the shooter's own.
		FTestWorld Test;
		ASweepSnipeDummy* Target = Test.Dummy(FVector(2000, 150, 0));
		ASweepSnipeCharacter* Shooter = Rocketeer(Test, FVector::ZeroVector, FRotator(-4.8, 0, 0));
		Shooter->GetLauncher()->PressTrigger();
		Test.Run(1.3f);
		TestTrue(TEXT("A near miss kills"), Target->FindComponentByClass<UVitalsComponent>()->IsDead());
		TestFalse(TEXT("Far from the shooter"), Shooter->GetVitals()->IsDead());
		Test.Box(FVector(200, 0, 150), FVector(0.2, 4, 3));
		Shooter->GetController()->SetControlRotation(FRotator::ZeroRotator);
		Test.Run(0.1f);
		Shooter->GetLauncher()->PressTrigger();
		Test.Run(0.4f);
		TestTrue(TEXT("Too close kills the shooter"), Shooter->GetVitals()->IsDead());
	}
	{
		// Shot down by the rifle, with the aim beside it: the sweep covers it as it does a player.
		FTestWorld Test;
		ASweepSnipeCharacter* Sniper = Player(Test, FVector::ZeroVector, FRotator::ZeroRotator);
		ASweepSnipeDummy* Behind = Test.Dummy(FVector(4000, 0, 0));
		Test.Run(0.5f);
		const FVector Eye = Sniper->GetPawnViewLocation();
		ARocket* Rocket = ARocket::Launch(*Test.World, nullptr, FVector(3000, -400, Eye.Z), FVector(0, 1, 0));
		Test.Run(0.1f);
		TestFalse(TEXT("Flying"), Rocket->HasExploded());
		FSweepSurface Surface;
		Surface.Prev.Origin = Surface.Cur.Origin = Eye;
		Surface.Prev.Direction = (Rocket->GetSimPosition() - Eye).RotateAngleAxis(-1.5, FVector::UpVector).GetSafeNormal();
		Surface.Cur.Direction = Surface.Prev.Direction.RotateAngleAxis(0.5, FVector::UpVector);
		Surface.Range = USweepSnipeSettings::Get().HitscanRangeCm();
		USweepSnipeSimSubsystem* Sim = Test.World->GetSubsystem<USweepSnipeSimSubsystem>();
		Sim->FireAuthoritativeShot(Sniper->GetRifle(), 1, Surface, 0.0);
		TestFalse(TEXT("A miss is a miss"), Rocket->HasExploded());
		Surface.Cur.Direction = Surface.Prev.Direction.RotateAngleAxis(3.0, FVector::UpVector);
		Sim->FireAuthoritativeShot(Sniper->GetRifle(), 2, Surface, 0.0);
		TestTrue(TEXT("Shot down"), Rocket->HasExploded());
		TestFalse(TEXT("Nobody near it"), Behind->FindComponentByClass<UVitalsComponent>()->IsDead());
	}
	{
		// A grenade going off beside its path sends it tumbling, and it explodes where it lands.
		FTestWorld Test;
		ARocket* Rocket = ARocket::Launch(*Test.World, nullptr, FVector(0, 0, 400), FVector(1, 0, 0));
		TestTrue(TEXT("Drawn at the tube from the start, not round the shooter's eye: a paused replay may never tick it"),
			Rocket->GetActorLocation().Equals(URocketLauncherComponent::GetMuzzleLocation(FVector(0, 0, 400), FVector(1, 0, 0)), 0.1));
		Test.Run(0.1f);
		ARocket::KnockAll(*Test.World, Rocket->GetSimPosition() + FVector(0, -150, 0), 500.f);
		TestTrue(TEXT("Tumbles"), Rocket->IsTumbling() && !Rocket->HasExploded());
		Test.Run(1.5f);
		TestTrue(TEXT("Explodes on the ground, off to the side"), Rocket->HasExploded() && Rocket->GetSimPosition().Y > 100.0 && Rocket->GetSimPosition().Z < 20.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeLauncherHandlingTest, "SweepSnipe.Rockets.Handling", TestFlags)
bool FSweepSnipeLauncherHandlingTest::RunTest(const FString& Parameters)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	FTestWorld Test;
	ASweepSnipeCharacter* Shooter = Player(Test, FVector::ZeroVector, FRotator(20, 0, 0));
	USniperRifleComponent* Rifle = Shooter->GetRifle();
	URocketLauncherComponent* Launcher = Shooter->GetLauncher();
	UWeaponSlotsComponent* Slots = Shooter->GetWeaponSlots();
	Test.Run(0.5f);

	Slots->PressSwitch();
	TestTrue(TEXT("Nothing to change to"), Slots->GetHeld() == EHeldWeapon::Rifle && !Slots->IsSwitching());
	Launcher->PressTrigger();
	Test.Run(0.3f);
	TestNull(TEXT("Nor to fire"), FindRocket(Test));

	TestEqual(TEXT("All four taken"), Launcher->PickUp(4), 0);
	TestTrue(TEXT("Two loaded, two spare, and the rifle still in hand"), Launcher->GetMagazineAmmo() == 2 && Launcher->GetReserveAmmo() == 2 && Slots->GetHeld() == EHeldWeapon::Rifle);
	Rifle->CycleZoom();
	Slots->PressSwitch();
	TestTrue(TEXT("Out of the scope, and into the launcher"), !Rifle->IsScoped() && Slots->GetHeld() == EHeldWeapon::Launcher && Slots->IsSwitching());
	Launcher->PressTrigger();
	Shooter->GetMelee()->PressMelee();
	Shooter->GetGrenades()->PressThrow();
	Test.Run(0.3f);
	TestTrue(TEXT("Hands busy meanwhile"), Launcher->GetRockets() == 4 && !Shooter->GetMelee()->IsAttacking() && !Shooter->GetGrenades()->IsThrowing());
	Test.Run(0.5f);

	const int32 Rounds = Rifle->GetMagazineAmmo();
	Rifle->PressTrigger();
	Test.Run(0.3f);
	TestEqual(TEXT("The rifle is put away"), Rifle->GetMagazineAmmo(), Rounds);
	Launcher->CycleZoom();
	TestEqual(TEXT("Zooms 2x"), Launcher->GetMagnification(), 2.f);
	Launcher->CycleZoom();
	TestFalse(TEXT("And back"), Launcher->IsScoped());

	Launcher->PressTrigger();
	Test.Run(0.4f);
	Launcher->PressTrigger();
	Test.Run(0.1f);
	TestEqual(TEXT("Not faster than the next one feeds"), Launcher->GetMagazineAmmo(), 1);
	Test.Run(0.4f);
	Launcher->PressTrigger();
	Test.Run(0.1f);
	TestEqual(TEXT("The second rocket"), Launcher->GetMagazineAmmo(), 0);
	Test.Run(1.f);
	Launcher->PressTrigger();
	Test.Run(0.1f);
	TestTrue(TEXT("Empty, the trigger reloads"), Launcher->IsReloading());
	Slots->PressSwitch();
	TestFalse(TEXT("Changing guns gives that up"), Launcher->IsReloading());
	Test.Run(1.f);
	TestTrue(TEXT("Its rockets stay in reserve"), Launcher->GetMagazineAmmo() == 0 && Launcher->GetReserveAmmo() == 2);
	Slots->PressSwitch();
	Test.Run(0.8f);
	Launcher->RequestReload();
	Test.Run(Settings.LauncherReloadSeconds + 0.2f);
	TestTrue(TEXT("Both in one reload"), Launcher->GetMagazineAmmo() == 2 && Launcher->GetReserveAmmo() == 0);

	Launcher->PressTrigger();
	Test.Run(1.f);
	Launcher->PressTrigger();
	Test.Run(0.2f);
	TestTrue(TEXT("The last one gone"), Launcher->GetRockets() == 0 && Slots->GetHeld() == EHeldWeapon::Launcher);
	Test.Run(1.8f);
	TestTrue(TEXT("Thrown away, for the rifle"), !Launcher->IsCarried() && Slots->GetHeld() == EHeldWeapon::Rifle);
	Rifle->PressTrigger();
	Test.Run(0.2f);
	TestEqual(TEXT("Which fires"), Rifle->GetMagazineAmmo(), Rounds - 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeCarriedTest, "SweepSnipe.Combat.Carried", TestFlags)
bool FSweepSnipeCarriedTest::RunTest(const FString& Parameters)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	FTestWorld Test;
	ASweepSnipeCharacter* Carrier = Player(Test, FVector::ZeroVector, FRotator::ZeroRotator);
	auto Shown = [Carrier](const TCHAR* Name) -> const UStaticMesh*
	{
		const UStaticMeshComponent* Part = FindObjectFast<UStaticMeshComponent>(Carrier, Name);
		return Part && Part->GetVisibleFlag() ? Part->GetStaticMesh().Get() : nullptr;
	};
	auto OnBelt = [&Shown]() { return (Shown(TEXT("BeltGrenade0")) ? 1 : 0) + (Shown(TEXT("BeltGrenade1")) ? 1 : 0); };
	const UObject* RifleMesh = Settings.RifleMesh.TryLoad();
	const UObject* LauncherMesh = Settings.LauncherMesh.TryLoad();
	Test.Run(0.3f);
	TestEqual(TEXT("Both grenades on the belt"), OnBelt(), 2);
	TestNull(TEXT("Nothing on the back"), Shown(TEXT("BackGun")));

	Carrier->GetGrenades()->PressThrow();
	Test.Run(0.1f);
	TestTrue(TEXT("The one in the hand isn't on the belt"), Carrier->GetGrenades()->GetCount() == 2 && OnBelt() == 1);
	Test.Run(1.2f);
	TestTrue(TEXT("Thrown"), Carrier->GetGrenades()->GetCount() == 1 && OnBelt() == 1);
	Carrier->GetGrenades()->PressThrow();
	Test.Run(1.3f);
	TestEqual(TEXT("None left"), OnBelt(), 0);
	Carrier->GetGrenades()->PickUp();
	Test.Run(0.1f);
	TestEqual(TEXT("One picked up"), OnBelt(), 1);

	Carrier->GetLauncher()->PickUp(4);
	Test.Run(0.1f);
	TestTrue(TEXT("A launcher goes on the back"), Shown(TEXT("BackGun")) == LauncherMesh);
	Carrier->GetWeaponSlots()->PressSwitch();
	Test.Run(1.f);
	TestTrue(TEXT("In the hands, the rifle does"), Shown(TEXT("BackGun")) == RifleMesh);
	Carrier->GetWeaponSlots()->PressSwitch();
	Test.Run(1.f);
	TestTrue(TEXT("And back"), Shown(TEXT("BackGun")) == LauncherMesh);

	Carrier->GetVitals()->ApplyBlast(0.f, true, nullptr, FVector::ZeroVector, FVector::UpVector, EWeaponKind::Grenade);
	Test.Run(0.1f);
	TestTrue(TEXT("The dead show nothing"), OnBelt() == 0 && !Shown(TEXT("BackGun")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeLauncherPickupTest, "SweepSnipe.Rockets.Pickup", TestFlags)
bool FSweepSnipeLauncherPickupTest::RunTest(const FString& Parameters)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	FTestWorld Test;
	ALauncherPickup* Pickup = Test.World->SpawnActor<ALauncherPickup>(FVector(300, 0, 16), FRotator(0, 0, -90));
	ASweepSnipeCharacter* Taker = Player(Test, FVector::ZeroVector, FRotator::ZeroRotator);
	Test.Run(0.3f);
	TestFalse(TEXT("Nobody starts with one"), Taker->GetLauncher()->IsCarried());
	Taker->SetActorLocation(FVector(300, 0, 91));
	Test.Run(0.2f);
	TestTrue(TEXT("Taken"), !Pickup->IsAvailable() && Taker->GetLauncher()->GetRockets() == Settings.LauncherPickupRockets);
	AItemPickup::RestoreAll(*Test.World);
	Test.Run(0.2f);
	TestTrue(TEXT("A second one is rockets"), !Pickup->IsAvailable() && Taker->GetLauncher()->GetRockets() == 2 * Settings.LauncherPickupRockets);
	AItemPickup::RestoreAll(*Test.World);
	Test.Run(0.2f);
	TestTrue(TEXT("And with eight there's no room"), Pickup->IsAvailable() && Taker->GetLauncher()->GetRockets() == 8);

	// Whoever dies with one drops it, with what was left.
	Taker->SetActorLocation(FVector(2000, 0, 91));
	Taker->GetWeaponSlots()->PressSwitch();
	Test.Run(0.8f);
	Taker->GetController()->SetControlRotation(FRotator(30, 0, 0));
	Test.Run(0.1f);
	Taker->GetLauncher()->PressTrigger();
	Test.Run(0.2f);
	Taker->GetVitals()->ApplyBlast(0.f, true, nullptr, FVector::ZeroVector, FVector::UpVector, EWeaponKind::Grenade);
	Test.Run(1.f);
	ALauncherPickup* Dropped = nullptr;
	for (TActorIterator<ALauncherPickup> It(Test.World); It; ++It)
	{
		Dropped = *It != Pickup ? *It : Dropped;
	}
	if (!TestNotNull(TEXT("Dropped"), Dropped))
	{
		return false;
	}
	TestFalse(TEXT("The dead have none"), Taker->GetLauncher()->IsCarried());
	TestTrue(TEXT("On the ground"), Dropped->GetActorLocation().Z < 25.0);
	const TWeakObjectPtr<ALauncherPickup> WeakDropped(Dropped);
	ASweepSnipeCharacter* Next = Player(Test, FVector(2000, 100, 0), FRotator::ZeroRotator);
	Next->SetActorLocation(FVector(2000, 30, 91));
	Test.Run(0.3f);
	TestTrue(TEXT("The next one gets the seven left"), Next->GetLauncher()->GetRockets() == 7);
	TestFalse(TEXT("And it's gone for good"), WeakDropped.IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeLauncherAnimationTest, "SweepSnipe.Rockets.Animation", TestFlags)
bool FSweepSnipeLauncherAnimationTest::RunTest(const FString& Parameters)
{
	using namespace SweepSnipe::LauncherAnimation;
	for (const float Fraction : { 0.f, 1.f })
	{
		const FSwitchPose Switch = EvaluateSwitch(Fraction);
		TestTrue(TEXT("So does a change of guns"), Switch.Offset.IsNearlyZero(0.01) && Switch.Turn.IsNearlyZero(0.01));
	}
	const FTransform InBreech = EvaluateRest(1).BreechRocket;
	TestTrue(TEXT("The tray tips a rocket onto the tube's axis"), InBreech.TransformPosition(RocketOnTray).Equals(BreechAxis, 0.05));

	// Whatever moves gets there without a jump, and rockets don't appear or vanish in view.
	struct FCase { int32 From; int32 To; };
	for (const FCase& Case : { FCase{ 0, 2 }, FCase{ 0, 1 }, FCase{ 1, 2 } })
	{
		const FString Name = FString::Printf(TEXT(" (%d to %d)"), Case.From, Case.To);
		auto Same = [](const FPose& A, const FPose& B, float Cm)
		{
			auto Near = [Cm](const FTransform& X, const FTransform& Y) { return X.TransformPosition(RocketOnTray).Equals(Y.TransformPosition(RocketOnTray), Cm); };
			return A.Held.RifleOffset.Equals(B.Held.RifleOffset, Cm) && A.Held.RifleTurn.Equals(B.Held.RifleTurn, Cm) && Near(A.Sleeve, B.Sleeve) && Near(A.Tray, B.Tray)
				&& (A.Held.LeftHand.Weight < 0.05f || A.Held.LeftHand.Grip.GetLocation().Equals(B.Held.LeftHand.Grip.GetLocation(), Cm))
				&& (!A.bBreechRocket || !B.bBreechRocket || Near(A.BreechRocket, B.BreechRocket)) && (!A.bTrayRocket || !B.bTrayRocket || Near(A.TrayRocket, B.TrayRocket));
		};
		auto Count = [](const FPose& Pose) { return int32(Pose.bBreechRocket) + int32(Pose.bTrayRocket); };
		constexpr int32 Steps = 2000;
		FPose Before = EvaluateReload(0.f, Case.From, Case.To);
		TestTrue(TEXT("Starts at rest") + Name, Same(Before, EvaluateRest(Case.From), 0.01f) && Before.Held.LeftHand.Weight == 0.f && Count(Before) == Case.From);
		for (int32 Step = 1; Step <= Steps; ++Step)
		{
			const FPose Pose = EvaluateReload(float(Step) / Steps, Case.From, Case.To);
			if (!Same(Before, Pose, 2.f))
			{
				AddError(FString::Printf(TEXT("A jump at %.3f"), float(Step) / Steps) + Name);
			}
			if (Count(Pose) < Count(Before) || (Count(Pose) > Count(Before) && Pose.TrayRocket.GetLocation().Z > -60.0))
			{
				AddError(FString::Printf(TEXT("A rocket comes or goes at %.3f"), float(Step) / Steps) + Name);
			}
			Before = Pose;
		}
		TestTrue(TEXT("Ends at rest") + Name, Same(Before, EvaluateRest(Case.To), 0.01f) && Before.Held.LeftHand.Weight == 0.f && Count(Before) == Case.To);
	}
	TestTrue(TEXT("After a shot the next rocket leaves the tray for the breech"), EvaluateShot(0.f, 1).BreechRocket.Equals(FTransform::Identity, 0.01) && !EvaluateShot(0.f, 1).bTrayRocket
		&& EvaluateShot(ShotSeconds - 0.01f, 1).BreechRocket.Equals(InBreech, 0.01));
	TestFalse(TEXT("After the last nothing does"), EvaluateShot(0.3f, 0).bBreechRocket);
	TestTrue(TEXT("And nothing moves"), EvaluateShot(0.3f, 0).Sleeve.Equals(FTransform::Identity) && GetShotCues(0).IsEmpty());

	// In the hands others see: both on it at rest, standing or crouched, and pointing along the aim.
	FTestWorld Test;
	ASweepSnipeCharacter* Holder = Rocketeer(Test, FVector::ZeroVector, FRotator::ZeroRotator);
	TArray<UStaticMeshComponent*> Parts;
	Holder->GetComponents(Parts);
	auto Find = [&Parts](const TCHAR* Name) { return *Parts.FindByPredicate([Name](const UStaticMeshComponent* Part) { return Part->GetName() == Name; }); };
	const UStaticMeshComponent* Held = Find(TEXT("WorldLauncher"));
	const UStaticMeshComponent* Breech = Find(TEXT("WorldBreechRocket"));
	const UStaticMeshComponent* Tray = Find(TEXT("WorldTrayRocket"));
	TestTrue(TEXT("The launcher shows, the rifle doesn't"), Held->IsVisible() && Breech->IsVisible() && Tray->IsVisible() && !Find(TEXT("WorldRifle"))->IsVisible());
	Test.Run(1.f);
	for (const float Pitch : { 0.f, 50.f, -50.f })
	{
		Holder->GetController()->SetControlRotation(FRotator(Pitch, 0, 0));
		Test.Run(0.3f);
		const FVector Left = Held->GetComponentTransform().InverseTransformPosition(Holder->GetMesh()->GetSocketLocation(TEXT("hand_l")));
		const FVector Right = Held->GetComponentTransform().InverseTransformPosition(Holder->GetMesh()->GetSocketLocation(TEXT("hand_r")));
		AddInfo(FString::Printf(TEXT("LAUNCHER head at %s"), *Held->GetComponentTransform().InverseTransformPosition(Holder->GetMesh()->GetSocketLocation(TEXT("head"))).ToCompactString()));
		AddInfo(FString::Printf(TEXT("LAUNCHER at %.0f degrees: left hand %s, right hand %s"), Pitch, *Left.ToCompactString(), *Right.ToCompactString()));
		// Where the rifle's stance has them, which the launcher is shaped for.
		TestTrue(TEXT("Left hand on the fore-end"), Left.Equals(FVector(33.2, -9.2, -3.3), 5.0));
		TestTrue(TEXT("Right hand on the grip"), Right.Equals(FVector(-3.0, 0.0, -5.0), 3.0));
		TestTrue(TEXT("Points along the aim"), FMath::Abs(Held->GetForwardVector().Rotation().Pitch - Pitch) < 3.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeRocketSmokeTest, "SweepSnipe.Rockets.Smoke", TestFlags)
bool FSweepSnipeRocketSmokeTest::RunTest(const FString& Parameters)
{
	using namespace SweepSnipe::PlasmaSmoke;
	FRandomStream Random(3);
	TArray<FPuff> Puffs = BuildBackblast(FVector3f(1.f, 0.f, 0.f), Random);
	for (const FPuff& Puff : Puffs)
	{
		TestTrue(TEXT("Behind the shooter's eye, always"), Evaluate(Puff, 0.05f).Position.X < -100.f && Evaluate(Puff, 0.5f).Position.X < -100.f);
	}
	const FPuff Trail = MakeTrailPuff(FVector3f::ZeroVector, FVector3f(1.f, 0.f, 0.f), 1.5f, 1.f, 2.f, Random);
	TestTrue(TEXT("Hangs, then clears"), Evaluate(Trail, 2.5f).Opacity > 0.1f && Evaluate(Trail, 3.6f).Opacity == 0.f);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

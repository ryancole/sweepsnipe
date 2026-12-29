// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/SweepSnipeSimSubsystem.h"
#include "Combat/VitalsComponent.h"
#include "Misc/AutomationTest.h"
#include "Player/SweepSnipeCharacter.h"
#include "Settings/SweepSnipeSettings.h"
#include "Tests/TestWorld.h"
#include "Weapons/SniperRifleComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeNoScopeTest, "SweepSnipe.Combat.NoScope", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeNoScopeTest::RunTest(const FString& Parameters)
{
	for (const bool bScoped : { false, true })
	{
		SweepSnipeTests::FTestWorld Test;
		ASweepSnipeCharacter* Sniper = Test.World->SpawnActor<ASweepSnipeCharacter>(FVector(0, 0, 91), FRotator::ZeroRotator);
		const ASweepSnipeDummy* Dummy = Test.Dummy(FVector(2000, 0, 0));
		Test.Run(0.5f);
		if (bScoped)
		{
			Sniper->GetRifle()->CycleZoom();
		}
		TestEqual(TEXT("In the scope"), Sniper->GetRifle()->IsScoped(), bScoped);

		TArray<SweepSnipe::Ballistics::FSectionCapsule> Capsules;
		USweepSnipeSimSubsystem* Sim = Test.World->GetSubsystem<USweepSnipeSimSubsystem>();
		Sim->GatherCapsules(-1.0, Sniper, Capsules);
		const SweepSnipe::Ballistics::FSectionCapsule* Head = Capsules.FindByPredicate([](const SweepSnipe::Ballistics::FSectionCapsule& Capsule) { return Capsule.Type == EDamageSection::Head; });
		if (!TestNotNull(TEXT("A head to aim at"), Head))
		{
			return false;
		}
		SweepSnipe::Ballistics::FSweepSurface Surface;
		Surface.Prev.Origin = Surface.Cur.Origin = Sniper->GetPawnViewLocation();
		Surface.Prev.Direction = Surface.Cur.Direction = (0.5 * (Head->A + Head->B) - Surface.Cur.Origin).GetSafeNormal();
		Surface.Range = USweepSnipeSettings::Get().HitscanRangeCm();
		Sim->FireAuthoritativeShot(Sniper->GetRifle(), 1, Surface, 0.0);
		const UVitalsComponent* Vitals = Dummy->FindComponentByClass<UVitalsComponent>();
		TestTrue(TEXT("Dead"), Vitals->IsDead());
		TestEqual(TEXT("The death blow knows it was without the scope"), Vitals->GetDeathBlow().bNoScope, !bScoped);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

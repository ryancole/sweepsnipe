// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/ParticleEffects.h"
#include "Misc/AutomationTest.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraSystem.h"
#include "Settings/SweepSnipeSettings.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeParticleEffectsTest, "SweepSnipe.Effects.Particles", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeParticleEffectsTest::RunTest(const FString& Parameters)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	auto Check = [this](const FSoftObjectPath& Path, const TCHAR* Parameter)
	{
		const UNiagaraSystem* System = Cast<UNiagaraSystem>(Path.TryLoad());
		const FString Name = Path.GetAssetName();
		if (!TestNotNull(*Name, System))
		{
			return;
		}
		TestTrue(*(Name + TEXT(" is compiled")), System->IsValid());
		TestTrue(*(Name + TEXT(" has something in it")), System->GetEmitterHandles().Num() > 0);
		if (Parameter)
		{
			TArray<FNiagaraVariable> Variables;
			System->GetExposedParameters().GetParameters(Variables);
			TestTrue(*(Name + TEXT(" takes ") + Parameter), Variables.ContainsByPredicate([Parameter](const FNiagaraVariable& Variable) { return Variable.GetName() == FName(Parameter); }));
		}
	};
	TestEqual(TEXT("An effect for each surface"), Settings.BulletImpacts.Num(), 4);
	for (const TPair<ESurface, FSurfaceImpact>& Impact : Settings.BulletImpacts)
	{
		Check(Impact.Value.Effect, TEXT("User.Normal"));
	}
	Check(Settings.ShieldHitEffect, TEXT("User.Normal"));
	Check(Settings.ShieldBreakEffect, nullptr);
	Check(Settings.VentSprayEffect, TEXT("User.Direction"));
	for (const FPlayableMap& Map : Settings.Maps)
	{
		for (const FMapEffect& Effect : Map.Effects)
		{
			Check(Effect.Effect, nullptr);
			// As with what it sounds like: neither end may be harder to see in.
			for (const FVector& Place : Effect.Places)
			{
				TestTrue(TEXT("Both ends get the same"), Effect.Places.ContainsByPredicate([&Place](const FVector& Other) { return Other.Equals(FVector(-Place.X, -Place.Y, Place.Z), 1.0); }));
			}
		}
	}

	FVector Normal;
	const FVector Front = ParticleEffects::FindShield(FVector(100.0, 0.0, 90.0), FVector(118.0, 0.0, 130.0), Normal);
	TestTrue(TEXT("A shield is round the body, where it's hit"), Front.Equals(FVector(132.0, 0.0, 130.0), 0.1) && Normal.Equals(FVector::ForwardVector, 0.001));
	const FVector Far = ParticleEffects::FindShield(FVector::ZeroVector, FVector(0.0, 400.0, -300.0), Normal);
	TestTrue(TEXT("Also for an explosion some way off"), Far.Size2D() < 40.0 && Far.Y > 0.0 && Far.Z >= -85.0 - 32.0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

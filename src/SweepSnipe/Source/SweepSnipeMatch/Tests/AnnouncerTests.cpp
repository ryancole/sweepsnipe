// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/VitalsComponent.h"
#include "Engine/Player.h"
#include "Game/AnnouncerRules.h"
#include "Game/SweepSnipeDuelGameMode.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/PlayerStart.h"
#include "Misc/AutomationTest.h"
#include "Player/SweepSnipeCharacter.h"
#include "Player/SweepSnipePlayerController.h"
#include "Settings/SweepSnipeMatchSettings.h"
#include "Tests/TestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SweepSnipe;

namespace SweepSnipeAnnouncerTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeAnnouncerRulesTest, "SweepSnipe.Game.Announcer.Rules", SweepSnipeAnnouncerTests::TestFlags)
bool FSweepSnipeAnnouncerRulesTest::RunTest(const FString& Parameters)
{
	const FAnnouncerParams Params;
	auto Is = [&](const TCHAR* What, const FKillFacts& Kill, TOptional<EAnnouncement> Expected) { TestTrue(What, PickAnnouncement(Kill, Params) == Expected); };
	FKillFacts Rifle;
	Rifle.Weapon = EWeaponKind::Rifle;
	Is(TEXT("Nothing for a body shot"), Rifle, {});
	Rifle.bHead = true;
	Is(TEXT("Headshot"), Rifle, EAnnouncement::Headshot);
	Rifle.Metres = 80.f;
	Is(TEXT("Far off, that matters more"), Rifle, EAnnouncement::LongShot);
	Rifle.bNoScope = true;
	Is(TEXT("Without the scope, even more"), Rifle, EAnnouncement::NoScope);
	Rifle.bNoScope = false;
	Rifle.Streak = 3;
	Is(TEXT("The third in a row matters most"), Rifle, EAnnouncement::Streak);
	Rifle.Streak = 4;
	Is(TEXT("Not the fourth"), Rifle, EAnnouncement::LongShot);
	Rifle.Streak = 6;
	Is(TEXT("The sixth again"), Rifle, EAnnouncement::Streak);

	FKillFacts Grenade;
	Grenade.Weapon = EWeaponKind::Grenade;
	Grenade.Metres = 100.f;
	Is(TEXT("Nothing for a grenade nearby, however far it was thrown"), Grenade, {});
	Grenade.bStuck = true;
	Is(TEXT("Stuck to them"), Grenade, EAnnouncement::StuckKill);
	FKillFacts Rocket;
	Rocket.Weapon = EWeaponKind::Rocket;
	Is(TEXT("Rocket"), Rocket, EAnnouncement::RocketKill);
	FKillFacts Melee;
	Melee.Weapon = EWeaponKind::Melee;
	Is(TEXT("Nothing for a melee kill from the front"), Melee, {});
	Melee.bFromBehind = true;
	Is(TEXT("Backstab"), Melee, EAnnouncement::Backstab);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeAnnouncerDuelTest, "SweepSnipe.Game.Announcer.Duel", SweepSnipeAnnouncerTests::TestFlags)
bool FSweepSnipeAnnouncerDuelTest::RunTest(const FString& Parameters)
{
	USweepSnipeMatchSettings& Settings = *GetMutableDefault<USweepSnipeMatchSettings>();
	const TGuardValue<int32> KillsToWin(Settings.DuelKillsToWin, 5);
	const TGuardValue<int32> StreakKills(Settings.StreakKills, 3);
	const TGuardValue<float> LongShot(Settings.LongShotMetres, 80.f);

	SweepSnipeTests::FTestWorld Test(ASweepSnipeDuelGameMode::StaticClass());
	ASweepSnipeDuelGameMode* GameMode = Test.World->GetAuthGameMode<ASweepSnipeDuelGameMode>();
	const ASweepSnipeGameState* State = Test.World->GetGameState<ASweepSnipeGameState>();
	ASweepSnipePlayerController* Players[2];
	for (int32 Index = 0; Index < 2; ++Index)
	{
		APlayerStart* Start = Test.World->SpawnActor<APlayerStart>(FVector(Index * 2000.0 - 1000.0, 0.0, 100.0), FRotator::ZeroRotator);
		Start->PlayerStartTag = FName(*FString::Printf(TEXT("Slot%d"), Index));
	}
	for (ASweepSnipePlayerController*& Player : Players)
	{
		Player = Test.World->SpawnActor<ASweepSnipePlayerController>();
		Player->Player = NewObject<UPlayer>(Player);
		GameMode->PostLogin(Player);
	}
	for (ASweepSnipePlayerController* Player : Players)
	{
		Player->GetPlayerState<ASweepSnipePlayerState>()->SetReady(true);
	}
	for (float Time = 0.f; Time < 30.f && State->GetDuelPhase() != EDuelPhase::Playing; Time += 0.1f)
	{
		Test.Run(0.1f);
	}
	if (!TestTrue(TEXT("The match is on"), State->GetDuelPhase() == EDuelPhase::Playing))
	{
		return false;
	}

	TOptional<EAnnouncement> Heard[2];
	// Once the victim is alive. Then checks what the killer hears, and that the victim hears nothing.
	auto Kill = [&](const TCHAR* What, int32 Victim, TOptional<EAnnouncement> Expected, TFunctionRef<void(UVitalsComponent&, AController*)> Hit)
	{
		auto VitalsOf = [&]()
		{
			const ASweepSnipeCharacter* Character = Cast<ASweepSnipeCharacter>(Players[Victim]->GetPawn());
			return Character ? Character->GetVitals() : nullptr;
		};
		for (float Time = 0.f; Time < 10.f && (!VitalsOf() || VitalsOf()->IsDead()); Time += 0.1f)
		{
			Test.Run(0.1f);
		}
		UVitalsComponent* Vitals = VitalsOf();
		if (!TestTrue(TEXT("The victim is alive"), Vitals && !Vitals->IsDead()))
		{
			return;
		}
		const int32 Killer = 1 - Victim;
		Hit(*Vitals, Players[Killer]);
		TestTrue(*FString::Printf(TEXT("%s: dead"), What), Vitals->IsDead());
		if (Expected)
		{
			Heard[Killer] = Expected;
		}
		TestTrue(*FString::Printf(TEXT("%s: the killer hears it"), What), Players[Killer]->GetLastAnnouncement() == Heard[Killer]);
		TestTrue(*FString::Printf(TEXT("%s: the victim doesn't"), What), Players[Victim]->GetLastAnnouncement() == Heard[Victim]);
	};
	const FVector Forward = FVector::ForwardVector;
	auto Headshot = [&](UVitalsComponent& Vitals, AController* Killer) { Vitals.ApplyHit(EDamageSection::Head, 1.f, Killer, FVector::ZeroVector, Forward); };
	auto NoScope = [&](UVitalsComponent& Vitals, AController* Killer) { Vitals.ApplyHit(EDamageSection::Head, 1.f, Killer, FVector::ZeroVector, Forward, true); };
	auto Backstab = [&](UVitalsComponent& Vitals, AController* Killer) { Vitals.ApplyMelee(0.f, true, Killer, FVector::ZeroVector, Forward, false); };
	auto Stuck = [&](UVitalsComponent& Vitals, AController* Killer) { Vitals.ApplyBlast(0.f, true, Killer, FVector::ZeroVector, Forward, EWeaponKind::Grenade, true); };
	auto Blast = [&](UVitalsComponent& Vitals, AController* Killer) { Vitals.ApplyBlast(0.f, true, Killer, FVector::ZeroVector, Forward, EWeaponKind::Grenade); };
	auto Suicide = [&](UVitalsComponent& Vitals, AController*) { Vitals.ApplyBlast(0.f, true, Players[0], FVector::ZeroVector, Forward, EWeaponKind::Rocket); };

	Kill(TEXT("A plain grenade kill"), 1, {}, Blast);
	Kill(TEXT("A headshot"), 1, EAnnouncement::Headshot, Headshot);
	Kill(TEXT("A suicide"), 0, {}, Suicide);
	Kill(TEXT("Dying ended the streak"), 1, EAnnouncement::Backstab, Backstab);
	Kill(TEXT("The other's stuck grenade"), 0, EAnnouncement::StuckKill, Stuck);
	Kill(TEXT("A kill without the scope"), 0, EAnnouncement::NoScope, NoScope);
	Kill(TEXT("Three in a row"), 0, EAnnouncement::Streak, Headshot);
	Kill(TEXT("The fourth"), 0, EAnnouncement::Backstab, Backstab);
	Kill(TEXT("The kill that wins"), 0, {}, Stuck);
	TestTrue(TEXT("That was the match"), State->GetDuelPhase() == EDuelPhase::MatchOver);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

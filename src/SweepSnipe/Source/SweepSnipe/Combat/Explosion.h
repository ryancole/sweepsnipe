// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Combat/GrenadeMath.h"

class AController;
class UDamageSectionsComponent;
enum class EWeaponKind : uint8;

/** What the grenade's and the rocket's explosions share. */
namespace SweepSnipe::Explosions
{
	/** First world geometry a ball meets on From -> To: the same that stops bullets. */
	SWEEPSNIPE_API bool SweepBall(const UWorld& World, const FVector& From, const FVector& To, float Radius, Ballistics::FWorldHit& OutHit);

	/** Nothing in the world between an explosion, or a blow, and a point. */
	SWEEPSNIPE_API bool IsExposed(const UWorld& World, const FVector& From, const FVector& Point);

	struct FResult
	{
		/** Anyone but whoever caused it. */
		bool bHitOther = false;
		bool bKilledOther = false;
	};

	/**
	 * Server: hurt everyone within Radius of Center whom the world doesn't shield from it, by how far their nearest body
	 * part is. Whoever is StuckTo always dies. Weapon is for the death blow.
	 */
	SWEEPSNIPE_API FResult Damage(UWorld& World, const FVector& Center, float Radius, TFunctionRef<Grenades::FBlast(float Distance)> BlastAt,
		AController* Cause, EWeaponKind Weapon, const UDamageSectionsComponent* StuckTo = nullptr);
}

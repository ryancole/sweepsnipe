// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "Settings/SweepSnipeSettings.h"
#include "ShotTypes.generated.h"

/** What the shooter's client sends for one shot: its view on the firing tick and the tick before. */
USTRUCT()
struct FShotRequest
{
	GENERATED_BODY()

	/** Increments by one per shot; seeds the spread so client and server agree. */
	UPROPERTY()
	int32 ShotId = 0;

	UPROPERTY()
	FVector_NetQuantize100 PrevOrigin;

	/** Unquantized: aim precision is the whole game. */
	UPROPERTY()
	FVector PrevDirection = FVector::ForwardVector;

	UPROPERTY()
	FVector_NetQuantize100 CurOrigin;

	UPROPERTY()
	FVector CurDirection = FVector::ForwardVector;

	/** The client's estimate of server time on the firing tick. */
	UPROPERTY()
	double ClientServerTime = 0.0;
};

/** One confirmed hit, sent to the shooter for hit markers and the debug view. */
USTRUCT()
struct FConfirmedHit
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<AActor> Target;

	UPROPERTY()
	FVector_NetQuantize Location;

	UPROPERTY()
	FVector_NetQuantizeNormal Normal;

	UPROPERTY()
	EDamageSection Section = EDamageSection::None;

	UPROPERTY()
	bool bKilled = false;

	UPROPERTY()
	bool bPassedThrough = false;

	UPROPERTY()
	bool bHitscan = false;

	/** The section as the server saw it (rewound), for the debug view. */
	UPROPERTY()
	FVector_NetQuantize SectionA;

	UPROPERTY()
	FVector_NetQuantize SectionB;

	UPROPERTY()
	float SectionRadius = 0.f;
};

/** Server's result for part of a shot's flight: path so far and what it hit. */
USTRUCT()
struct FShotResult
{
	GENERATED_BODY()

	UPROPERTY()
	int32 ShotId = 0;

	UPROPERTY()
	TArray<FVector_NetQuantize> Path;

	UPROPERTY()
	TArray<FConfirmedHit> Hits;

	/** Ricochet and impact points along the path. */
	UPROPERTY()
	TArray<FVector_NetQuantize> Ricochets;

	UPROPERTY()
	bool bFinished = false;
};

/** Where a bullet hit or bounced off the world. */
USTRUCT()
struct FShotImpact
{
	GENERATED_BODY()

	UPROPERTY()
	FVector_NetQuantize10 Location;

	UPROPERTY()
	FVector_NetQuantizeNormal Normal;

	UPROPERTY()
	bool bRicochet = false;
};

/** Sent to other clients so they can draw the shot: the hitscan path and where the projectile carries on from. */
USTRUCT()
struct FShotCosmetic
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FVector_NetQuantize> Path;

	/** What the hitscan path hit of the world. The projectile's own impacts come from flying it. */
	UPROPERTY()
	TArray<FShotImpact> Impacts;

	UPROPERTY()
	FVector_NetQuantizeNormal ContinueDirection;

	UPROPERTY()
	float ContinueSpeed = 0.f;

	UPROPERTY()
	float DistanceTravelled = 0.f;

	UPROPERTY()
	bool bContinues = false;
};

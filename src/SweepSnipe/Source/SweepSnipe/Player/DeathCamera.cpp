// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/DeathCamera.h"
#include "Combat/VitalsComponent.h"
#include "Effects/Corpse.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Settings/SweepSnipeSettings.h"

namespace
{
	/** Kept clear around the camera, so walls don't cut into the picture (cm). */
	constexpr float CameraRadius = 12.f;

	/** The focus is this far above the corpse's middle, which can lie closer to the floor than CameraRadius (cm). */
	constexpr float CorpseFocusLift = 30.f;

	/** How quickly the focus follows the body (higher is tighter); smooths out the ragdoll's jitter. */
	constexpr float FocusInterpSpeed = 12.f;

	/** The same for a body falling off the map, which would leave the picture otherwise. */
	constexpr float FallInterpSpeed = 60.f;

	/** Turns away from the player's own view direction to try, in order, when a wall is in the way. */
	constexpr float YawOffsets[] = { 0.f, 45.f, -45.f, 90.f, -90.f, 135.f, -135.f, 180.f };

	/** The furthest the camera can go from Focus toward Wanted without entering the world. */
	FVector KeepOutOfWalls(const UWorld& World, const FVector& Focus, const FVector& Wanted)
	{
		FHitResult Hit;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(SweepSnipeDeathCamera), /*bTraceComplex*/ false);
		const bool bBlocked = World.SweepSingleByObjectType(Hit, Focus, Wanted, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic),
			FCollisionShape::MakeSphere(CameraRadius), Params);
		if (bBlocked && Hit.bStartPenetrating)
		{
			// Focus is right against a wall, so the sphere has no way out of it: a line does.
			return World.LineTraceSingleByObjectType(Hit, Focus, Wanted, FCollisionObjectQueryParams(ECC_WorldStatic), Params)
				? Hit.Location + Hit.Normal * CameraRadius : Wanted;
		}
		return bBlocked ? Hit.Location : Wanted;
	}

	/** The death camera's angle on Focus closest to looking along Yaw that has room, else the one with the most room. */
	FRotator ChooseAngle(const UWorld& World, const FVector& Focus, float Yaw)
	{
		const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
		FRotator Best(-Settings.DeathCameraPitch, Yaw, 0.f);
		double BestRoom = -1.0;
		for (const float Offset : YawOffsets)
		{
			const FRotator Candidate(-Settings.DeathCameraPitch, Yaw + Offset, 0.f);
			const FVector Wanted = Focus - Candidate.Vector() * Settings.DeathCameraDistance;
			const double Room = FVector::Dist(Focus, KeepOutOfWalls(World, Focus, Wanted));
			if (Room > BestRoom + 1.0)
			{
				Best = Candidate;
				BestRoom = Room;
			}
		}
		return Best;
	}

	FVector CorpseFocus(const ACorpse& Corpse)
	{
		return Corpse.GetCenter() + FVector(0.0, 0.0, CorpseFocusLift);
	}

	bool IsAlive(const APawn& Pawn)
	{
		const UVitalsComponent* Vitals = Pawn.FindComponentByClass<UVitalsComponent>();
		return Vitals && !Vitals->IsDead();
	}
}

void FDeathCamera::Start(const UWorld& World, const FVector& InEyeLocation, const FRotator& InEyeRotation, const ACorpse* InCorpse, const APawn* InKiller, bool bInFell)
{
	Corpse = InCorpse;
	Killer = InKiller;
	EyeLocation = InEyeLocation;
	EyeRotation = InEyeRotation;
	Focus = InCorpse ? CorpseFocus(*InCorpse) : InEyeLocation;
	Angle = ChooseAngle(World, Focus, InEyeRotation.Yaw);
	Elapsed = 0.f;
	bOnKiller = false;
	bFell = bInFell;
}

bool FDeathCamera::Update(const UWorld& World, float DeltaSeconds, bool bMayShowKiller, FVector& OutLocation, FRotator& OutRotation)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	Elapsed += DeltaSeconds;

	bool bCut = false;
	const APawn* KillerPawn = Killer.Get();
	if (bMayShowKiller && !bOnKiller && KillerPawn && Elapsed >= Settings.DeathCameraKillerDelaySeconds && IsAlive(*KillerPawn))
	{
		bOnKiller = true;
		bCut = true;
		Focus = KillerPawn->GetPawnViewLocation();
		Angle = ChooseAngle(World, Focus, KillerPawn->GetActorRotation().Yaw);
	}

	if (bOnKiller)
	{
		if (KillerPawn && IsAlive(*KillerPawn))
		{
			Focus = KillerPawn->GetPawnViewLocation();
		}
	}
	else if (const ACorpse* Body = Corpse.Get())
	{
		Focus = FMath::VInterpTo(Focus, CorpseFocus(*Body), DeltaSeconds, bFell ? FallInterpSpeed : FocusInterpSpeed);
	}

	OutLocation = Focus - Angle.Vector() * Settings.DeathCameraDistance;
	OutRotation = Angle;
	if (!bOnKiller && Elapsed < Settings.DeathCameraPullBackSeconds)
	{
		const float Alpha = FMath::SmoothStep(0.f, Settings.DeathCameraPullBackSeconds, Elapsed);
		OutLocation = FMath::Lerp(EyeLocation, OutLocation, Alpha);
		OutRotation = FQuat::Slerp(EyeRotation.Quaternion(), Angle.Quaternion(), Alpha).Rotator();
	}
	OutLocation = KeepOutOfWalls(World, Focus, OutLocation);
	return bCut;
}

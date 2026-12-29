// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Combat/VitalsComponent.h"
#include "Settings/SweepSnipeSettings.h"

class USweepSnipeMatchSettings;

/** What the announcer says about a kill. Pure logic, so it can be unit tested. */
namespace SweepSnipe
{
	struct FAnnouncerParams
	{
		float LongShotMetres = 80.f;
		int32 StreakKills = 3;

		SWEEPSNIPEMATCH_API static FAnnouncerParams FromSettings(const USweepSnipeMatchSettings& Settings);
	};

	struct FKillFacts
	{
		EWeaponKind Weapon = EWeaponKind::None;
		bool bHead = false;
		/** Shot without looking through the scope. */
		bool bNoScope = false;
		bool bFromBehind = false;
		/** The grenade was stuck to them. */
		bool bStuck = false;
		/** From killer to victim. */
		float Metres = 0.f;
		/** The killer's kills since they last died, this one included. */
		int32 Streak = 1;
	};

	/** The most special thing about a kill, or nothing for an ordinary one. */
	SWEEPSNIPEMATCH_API TOptional<EAnnouncement> PickAnnouncement(const FKillFacts& Kill, const FAnnouncerParams& Params);
}

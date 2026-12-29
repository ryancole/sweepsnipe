// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/AnnouncerRules.h"
#include "Settings/SweepSnipeMatchSettings.h"

namespace SweepSnipe
{
	FAnnouncerParams FAnnouncerParams::FromSettings(const USweepSnipeMatchSettings& Settings)
	{
		FAnnouncerParams Params;
		Params.LongShotMetres = Settings.LongShotMetres;
		Params.StreakKills = Settings.StreakKills;
		return Params;
	}

	TOptional<EAnnouncement> PickAnnouncement(const FKillFacts& Kill, const FAnnouncerParams& Params)
	{
		if (Params.StreakKills > 1 && Kill.Streak > 0 && Kill.Streak % Params.StreakKills == 0)
		{
			return EAnnouncement::Streak;
		}
		switch (Kill.Weapon)
		{
		case EWeaponKind::Rifle:
			if (Kill.bNoScope)
			{
				return EAnnouncement::NoScope;
			}
			if (Kill.Metres >= Params.LongShotMetres)
			{
				return EAnnouncement::LongShot;
			}
			return Kill.bHead ? EAnnouncement::Headshot : TOptional<EAnnouncement>();
		case EWeaponKind::Grenade:
			return Kill.bStuck ? EAnnouncement::StuckKill : TOptional<EAnnouncement>();
		case EWeaponKind::Rocket:
			return EAnnouncement::RocketKill;
		case EWeaponKind::Melee:
			return Kill.bFromBehind ? EAnnouncement::Backstab : TOptional<EAnnouncement>();
		default:
			return {};
		}
	}
}

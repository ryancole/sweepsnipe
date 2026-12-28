// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/MatchRecord.h"
#include "Combat/VitalsComponent.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonWriter.h"

namespace SweepSnipe
{
	void FMatchRecord::OnKill(int32 KillerSlot, int32 VictimSlot, EWeaponKind Weapon, bool bHead)
	{
		if (VictimSlot == 0 || VictimSlot == 1)
		{
			++Players[VictimSlot].Deaths;
		}
		if ((KillerSlot != 0 && KillerSlot != 1) || KillerSlot == VictimSlot)
		{
			return;
		}
		FPlayer& Killer = Players[KillerSlot];
		++Killer.Kills;
		switch (Weapon)
		{
		case EWeaponKind::Rifle:
			++Killer.RifleKills;
			Killer.HeadshotKills += bHead ? 1 : 0;
			break;
		case EWeaponKind::Grenade: ++Killer.GrenadeKills; break;
		case EWeaponKind::Rocket: ++Killer.RocketKills; break;
		case EWeaponKind::Melee: ++Killer.MeleeKills; break;
		default: ensureMsgf(false, TEXT("A kill without a weapon: the service will refuse this match")); break;
		}
	}

	void FMatchRecord::OnShotFired(int32 Slot, int32 ShotId)
	{
		if (Slot == 0 || Slot == 1)
		{
			++Players[Slot].ShotsFired;
			Players[Slot].OpenShots.Add(ShotId);
		}
	}

	void FMatchRecord::OnShotHit(int32 Slot, int32 ShotId)
	{
		if ((Slot == 0 || Slot == 1) && Players[Slot].OpenShots.Remove(ShotId) > 0)
		{
			++Players[Slot].ShotsHit;
		}
	}

	FString FMatchRecord::ToJson() const
	{
		FString Json;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json);
		Writer->WriteObjectStart();
		Writer->WriteValue(TEXT("id"), Id.ToString(EGuidFormats::DigitsWithHyphensLower));
		Writer->WriteValue(TEXT("mode"), TEXT("Duel"));
		Writer->WriteValue(TEXT("map"), Map);
		Writer->WriteValue(TEXT("seconds"), Seconds);
		Writer->WriteValue(TEXT("killsToWin"), KillsToWin);
		Writer->WriteValue(TEXT("endedBy"), EndedBy == EEndedBy::Score ? TEXT("score") : TEXT("leaving"));
		Writer->WriteArrayStart(TEXT("players"));
		for (int32 Slot = 0; Slot < 2; ++Slot)
		{
			const FPlayer& Player = Players[Slot];
			Writer->WriteObjectStart();
			Writer->WriteValue(TEXT("slot"), Slot);
			if (Player.Bot)
			{
				Writer->WriteValue(TEXT("botDifficulty"), StaticEnum<EBotDifficulty>()->GetNameStringByValue(int64(*Player.Bot)).ToLower());
			}
			else
			{
				Writer->WriteValue(TEXT("account"), Player.AccountId);
			}
			Writer->WriteValue(TEXT("won"), Slot == Winner);
			Writer->WriteValue(TEXT("kills"), Player.Kills);
			Writer->WriteValue(TEXT("deaths"), Player.Deaths);
			Writer->WriteValue(TEXT("rifleKills"), Player.RifleKills);
			Writer->WriteValue(TEXT("headshotKills"), Player.HeadshotKills);
			Writer->WriteValue(TEXT("grenadeKills"), Player.GrenadeKills);
			Writer->WriteValue(TEXT("rocketKills"), Player.RocketKills);
			Writer->WriteValue(TEXT("meleeKills"), Player.MeleeKills);
			Writer->WriteValue(TEXT("shotsFired"), Player.ShotsFired);
			Writer->WriteValue(TEXT("shotsHit"), Player.ShotsHit);
			Writer->WriteObjectEnd();
		}
		Writer->WriteArrayEnd();
		Writer->WriteObjectEnd();
		Writer->Close();
		return Json;
	}
}

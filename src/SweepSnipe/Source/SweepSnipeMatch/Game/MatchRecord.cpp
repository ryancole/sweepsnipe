// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/MatchRecord.h"
#include "Combat/VitalsComponent.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonWriter.h"

namespace SweepSnipe
{
	void FMatchRecord::Join(int32 Slot, int32 Team, const FString& AccountId)
	{
		FPlayer* Player = Find(Slot);
		if (!Player)
		{
			Player = &Players.AddDefaulted_GetRef();
		}
		Player->Slot = Slot;
		Player->Team = Team;
		Player->AccountId = AccountId;
		Player->bLeft = false;
	}

	void FMatchRecord::Leave(int32 Slot)
	{
		if (FPlayer* Player = Find(Slot))
		{
			Player->bLeft = true;
		}
	}

	const FMatchRecord::FPlayer* FMatchRecord::FindLeft(const FString& AccountId) const
	{
		return AccountId.IsEmpty() ? nullptr : Players.FindByPredicate([&AccountId](const FPlayer& Player) { return Player.bLeft && Player.AccountId == AccountId; });
	}

	void FMatchRecord::OnKill(int32 KillerSlot, int32 VictimSlot, EWeaponKind Weapon, bool bHead)
	{
		FPlayer* Victim = Find(VictimSlot);
		if (Victim)
		{
			++Victim->Deaths;
		}
		FPlayer* Found = KillerSlot != VictimSlot ? Find(KillerSlot) : nullptr;
		if (!Found)
		{
			return;
		}
		FPlayer& Killer = *Found;
		if (Victim && Victim->Team == Killer.Team)
		{
			++Killer.FriendlyKills;
			return;
		}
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
		if (FPlayer* Player = Find(Slot))
		{
			++Player->ShotsFired;
			Player->OpenShots.Add(ShotId);
		}
	}

	void FMatchRecord::OnShotHit(int32 Slot, int32 ShotId)
	{
		FPlayer* Player = Find(Slot);
		if (Player && Player->OpenShots.Remove(ShotId) > 0)
		{
			++Player->ShotsHit;
		}
	}

	FString FMatchRecord::ToJson() const
	{
		FString Json;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json);
		Writer->WriteObjectStart();
		Writer->WriteValue(TEXT("id"), Id.ToString(EGuidFormats::DigitsWithHyphensLower));
		Writer->WriteValue(TEXT("mode"), Players.Num() == 2 ? TEXT("Duel") : TEXT("Teams"));
		Writer->WriteValue(TEXT("map"), Map);
		Writer->WriteValue(TEXT("seconds"), Seconds);
		Writer->WriteValue(TEXT("killsToWin"), KillsToWin);
		Writer->WriteValue(TEXT("endedBy"), EndedBy == EEndedBy::Score ? TEXT("score") : TEXT("leaving"));
		Writer->WriteValue(TEXT("rated"), bRated);
		Writer->WriteArrayStart(TEXT("players"));
		for (const FPlayer& Player : Players)
		{
			Writer->WriteObjectStart();
			Writer->WriteValue(TEXT("slot"), Player.Slot);
			Writer->WriteValue(TEXT("team"), Player.Team);
			Writer->WriteValue(TEXT("account"), Player.AccountId);
			Writer->WriteValue(TEXT("won"), HasWon(Player));
			Writer->WriteValue(TEXT("kills"), Player.Kills);
			Writer->WriteValue(TEXT("friendlyKills"), Player.FriendlyKills);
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

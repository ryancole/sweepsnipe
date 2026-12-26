// Copyright Epic Games, Inc. All Rights Reserved.

#include "Settings/SweepSnipeSettings.h"

namespace
{
	FDamageSectionDef MakeSection(FName Name, EDamageSection Type, FName BoneA, const FVector& OffsetA, FName BoneB, const FVector& OffsetB, float Radius)
	{
		FDamageSectionDef Def;
		Def.Name = Name;
		Def.Type = Type;
		Def.BoneA = BoneA;
		Def.OffsetA = OffsetA;
		Def.BoneB = BoneB;
		Def.OffsetB = OffsetB;
		Def.Radius = Radius;
		return Def;
	}

	FPlayableMap MakeMap(const TCHAR* Path, const FText& DisplayName, const FText& Description, bool bDuel)
	{
		FPlayableMap Map;
		Map.Map = FSoftObjectPath(Path);
		Map.DisplayName = DisplayName;
		Map.Description = Description;
		Map.bDuel = bDuel;
		return Map;
	}
}

USweepSnipeSettings::USweepSnipeSettings()
{
	ZoomLevels = { 4.f, 9.f };

	EasyBot.ReactionSeconds = 0.6f;
	EasyBot.AimSeconds = 0.95f;
	EasyBot.AimErrorDegrees = 2.4f;
	EasyBot.SweepDegrees = 2.f;
	EasyBot.TimingErrorSeconds = 0.025f;
	EasyBot.TurnDegreesPerSecond = 220.f;
	EasyBot.TrackingLagSeconds = 0.2f;
	EasyBot.GrenadeChance = 0.2f;
	// NormalBot is FBotSkill's own defaults.
	HardBot.ReactionSeconds = 0.2f;
	HardBot.AimSeconds = 0.25f;
	HardBot.AimErrorDegrees = 0.6f;
	HardBot.SweepDegrees = 4.f;
	HardBot.TimingErrorSeconds = 0.006f;
	HardBot.TurnDegreesPerSecond = 700.f;
	HardBot.TrackingLagSeconds = 0.08f;
	HardBot.GrenadeChance = 0.6f;
	BotNames = { TEXT("Bishop"), TEXT("Juniper"), TEXT("Moth"), TEXT("Tallow"), TEXT("Wren"), TEXT("Cinder"), TEXT("Osprey"), TEXT("Flint") };

	MainMenuMap = FSoftObjectPath(TEXT("/Game/Maps/MainMenu.MainMenu"));
	Maps = {
		MakeMap(TEXT("/Game/Maps/Range.Range"), NSLOCTEXT("SweepSnipeMaps", "Range", "Range"), NSLOCTEXT("SweepSnipeMaps", "RangeDetail", "Targets at every distance"), false),
		MakeMap(TEXT("/Game/Maps/Duel.Duel"), NSLOCTEXT("SweepSnipeMaps", "Duel", "Arena"), NSLOCTEXT("SweepSnipeMaps", "DuelDetail", "A walled lane with pillars and low cover"), true),
		MakeMap(TEXT("/Game/Maps/Basin.Basin"), NSLOCTEXT("SweepSnipeMaps", "Basin", "Basin"), NSLOCTEXT("SweepSnipeMaps", "BasinDetail", "Two bases, a ridge and a colonnade"), true),
		MakeMap(TEXT("/Game/Maps/Drydock.Drydock"), NSLOCTEXT("SweepSnipeMaps", "Drydock", "Drydock"), NSLOCTEXT("SweepSnipeMaps", "DrydockDetail", "A ship-repair hall, over and under the hull"), true),
		MakeMap(TEXT("/Game/Maps/Farfield.Farfield"), NSLOCTEXT("SweepSnipeMaps", "Farfield", "Farfield"), NSLOCTEXT("SweepSnipeMaps", "FarfieldDetail", "An open valley around a derelict radio dish"), true),
	};

	CharacterMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Characters/SKM_Soldier.SKM_Soldier"));
	IdleAnimation = FSoftObjectPath(TEXT("/Game/Characters/Mannequins/Anims/Rifle/MF_Rifle_Idle_ADS.MF_Rifle_Idle_ADS"));
	MoveBlendSpace = FSoftObjectPath(TEXT("/Game/SweepSnipe/Animation/BS_Rifle_Move.BS_Rifle_Move"));
	FallAnimation = FSoftObjectPath(TEXT("/Game/Characters/Mannequins/Anims/Rifle/Jump/MM_Rifle_Jump_Fall_Loop.MM_Rifle_Jump_Fall_Loop"));
	CrouchIdleAnimation = FSoftObjectPath(TEXT("/Game/Characters/Mannequins/Anims/Crouch/MM_Unarmed_Crouch_Idle.MM_Unarmed_Crouch_Idle"));
	CrouchMoveBlendSpace = FSoftObjectPath(TEXT("/Game/SweepSnipe/Animation/BS_Rifle_Crouch_Move.BS_Rifle_Crouch_Move"));
	CrouchEnterAnimation = FSoftObjectPath(TEXT("/Game/Characters/Mannequins/Anims/Crouch/MM_Unarmed_Crouch_Entry.MM_Unarmed_Crouch_Entry"));
	CrouchExitAnimation = FSoftObjectPath(TEXT("/Game/Characters/Mannequins/Anims/Crouch/MM_Unarmed_Crouch_Exit.MM_Unarmed_Crouch_Exit"));
	RifleMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/SM_Rifle.SM_Rifle"));
	RifleFrameMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/SM_Rifle_Frame.SM_Rifle_Frame"));
	RifleBoltMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/SM_Rifle_Bolt.SM_Rifle_Bolt"));
	RifleMagazineMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/SM_Rifle_Magazine.SM_Rifle_Magazine"));
	CasingMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/SM_Casing.SM_Casing"));
	GrenadeMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/SM_Grenade.SM_Grenade"));
	GrenadeSmokeMaterial = FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/M_PlasmaSmoke.M_PlasmaSmoke"));
	ScopeScreenMaterial = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/M_RifleScreen.M_RifleScreen"));
	ScopeThermalMaterial = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/M_ThermalFeed.M_ThermalFeed"));

	auto Sound = [](const TCHAR* Name) { return FSoftObjectPath(FString::Printf(TEXT("/Game/SweepSnipe/Audio/%s.%s"), Name, Name)); };
	FireSounds = { Sound(TEXT("S_RifleReport1")), Sound(TEXT("S_RifleReport2")), Sound(TEXT("S_RifleReport3")), Sound(TEXT("S_RifleReport4")) };
	CycleSound = Sound(TEXT("S_RifleCycle"));
	DryFireSound = Sound(TEXT("S_RifleDryFire"));
	for (int32 Index = 1; Index <= 6; ++Index)
	{
		BodyThudSounds.Add(Sound(*FString::Printf(TEXT("S_BodyThud%d"), Index)));
		FootstepSounds.Add(Sound(*FString::Printf(TEXT("S_Footstep%d"), Index)));
	}
	CasingBounceSound = Sound(TEXT("S_CasingBounce"));
	ZoomInSound = Sound(TEXT("S_ZoomIn"));
	ZoomOutSound = Sound(TEXT("S_ZoomOut"));
	ReloadSound = Sound(TEXT("S_RifleReload"));
	NearMissSound = Sound(TEXT("S_NearMiss"));
	WorldImpactSound = Sound(TEXT("S_WorldImpact"));
	RicochetSound = Sound(TEXT("S_Ricochet"));
	ShieldHitSound = Sound(TEXT("S_ShieldHit"));
	ShieldBreakSound = Sound(TEXT("S_ShieldBreak"));
	BodyHitSound = Sound(TEXT("S_BodyHit"));
	HeadshotSound = Sound(TEXT("S_Headshot"));
	GrenadeThrowSound = Sound(TEXT("S_GrenadeThrow"));
	GrenadeBounceSound = Sound(TEXT("S_GrenadeBounce"));
	GrenadeStickSound = Sound(TEXT("S_GrenadeStick"));
	GrenadeFuseSound = Sound(TEXT("S_GrenadeFuse"));
	GrenadeExplosionSound = Sound(TEXT("S_GrenadeExplosion"));
	GrenadePickupSound = Sound(TEXT("S_GrenadePickup"));
	LowShieldWarningSound = Sound(TEXT("S_LowShieldBeep"));
	ShieldRechargeSound = Sound(TEXT("S_ShieldRecharge"));

	// Defaults fit the UE5 mannequin (Manny) skeleton, and the head fits SKM_Soldier's helmet. Tune with ss.Debug.Sections. Overridden by DefaultGame.ini when present.
	DamageSections = {
		MakeSection(TEXT("Head"), EDamageSection::Head, TEXT("head"), FVector(6.f, 2.5f, 0.f), NAME_None, FVector(13.5f, 2.5f, 0.f), 13.f),
		MakeSection(TEXT("Neck"), EDamageSection::Body, TEXT("neck_01"), FVector::ZeroVector, TEXT("head"), FVector::ZeroVector, 7.f),
		MakeSection(TEXT("Torso"), EDamageSection::Body, TEXT("pelvis"), FVector(0.f, 0.f, 0.f), TEXT("spine_05"), FVector(5.f, 0.f, 0.f), 18.f),
		MakeSection(TEXT("UpperArmL"), EDamageSection::Limb, TEXT("upperarm_l"), FVector::ZeroVector, TEXT("lowerarm_l"), FVector::ZeroVector, 6.f),
		MakeSection(TEXT("LowerArmL"), EDamageSection::Limb, TEXT("lowerarm_l"), FVector::ZeroVector, TEXT("hand_l"), FVector(8.f, 0.f, 0.f), 5.f),
		MakeSection(TEXT("UpperArmR"), EDamageSection::Limb, TEXT("upperarm_r"), FVector::ZeroVector, TEXT("lowerarm_r"), FVector::ZeroVector, 6.f),
		MakeSection(TEXT("LowerArmR"), EDamageSection::Limb, TEXT("lowerarm_r"), FVector::ZeroVector, TEXT("hand_r"), FVector(-8.f, 0.f, 0.f), 5.f),
		MakeSection(TEXT("ThighL"), EDamageSection::Limb, TEXT("thigh_l"), FVector::ZeroVector, TEXT("calf_l"), FVector::ZeroVector, 9.f),
		MakeSection(TEXT("CalfL"), EDamageSection::Limb, TEXT("calf_l"), FVector::ZeroVector, TEXT("foot_l"), FVector::ZeroVector, 7.f),
		MakeSection(TEXT("ThighR"), EDamageSection::Limb, TEXT("thigh_r"), FVector::ZeroVector, TEXT("calf_r"), FVector::ZeroVector, 9.f),
		MakeSection(TEXT("CalfR"), EDamageSection::Limb, TEXT("calf_r"), FVector::ZeroVector, TEXT("foot_r"), FVector::ZeroVector, 7.f),
	};
}

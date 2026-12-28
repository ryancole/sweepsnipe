// Copyright Epic Games, Inc. All Rights Reserved.

#include "Settings/SweepSnipeSettings.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"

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

	FPlayableMap MakeMap(const TCHAR* Path, const FText& DisplayName, const FText& Description, const FVector& ViewLocation, const FRotator& ViewRotation)
	{
		FPlayableMap Map;
		Map.Map = FSoftObjectPath(Path);
		Map.DisplayName = DisplayName;
		Map.Description = Description;
		Map.LobbyViewLocation = ViewLocation;
		Map.LobbyViewRotation = ViewRotation;
		return Map;
	}
}

const FPlayableMap* USweepSnipeSettings::FindMap(const FString& Path) const
{
	const FString Package = UWorld::RemovePIEPrefix(FPackageName::ObjectPathToPackageName(Path));
	return Maps.FindByPredicate([&Package](const FPlayableMap& Map) { return Map.Map.GetLongPackageName() == Package; });
}

USweepSnipeSettings::USweepSnipeSettings()
{
	ZoomLevels = { 4.f, 9.f };
	LauncherZoomLevels = { 2.f };

	MainMenuMap = FSoftObjectPath(TEXT("/Game/Maps/MainMenu.MainMenu"));
	Maps = {
		MakeMap(TEXT("/Game/Maps/Drydock.Drydock"), NSLOCTEXT("SweepSnipeMaps", "Drydock", "Drydock"), NSLOCTEXT("SweepSnipeMaps", "DrydockDetail", "A ship-repair hall, over and under the hull"),
			FVector(-3400.0, -2900.0, 1000.0), FRotator(-8.0, 24.0, 0.0)),
		MakeMap(TEXT("/Game/Maps/Farfield.Farfield"), NSLOCTEXT("SweepSnipeMaps", "Farfield", "Farfield"), NSLOCTEXT("SweepSnipeMaps", "FarfieldDetail", "An open valley around a derelict radio dish"),
			FVector(-3800.0, -4000.0, 1600.0), FRotator(-12.0, 31.0, 0.0)),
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
	RifleViewFrameMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/SM_Rifle_ViewFrame.SM_Rifle_ViewFrame"));
	RifleBoltMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/SM_Rifle_Bolt.SM_Rifle_Bolt"));
	RifleMagazineMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/SM_Rifle_Magazine.SM_Rifle_Magazine"));
	CasingMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/SM_Casing.SM_Casing"));
	GrenadeMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/SM_Grenade.SM_Grenade"));
	LauncherMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/SM_Launcher.SM_Launcher"));
	LauncherFrameMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/SM_Launcher_Frame.SM_Launcher_Frame"));
	LauncherTubesMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/SM_Launcher_Tubes.SM_Launcher_Tubes"));
	RocketMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/SM_Rocket.SM_Rocket"));
	GrenadeSmokeMaterial = FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/M_PlasmaSmoke.M_PlasmaSmoke"));
	BulletMarkMaterial = FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/M_BulletMark.M_BulletMark"));
	BloodDropMaterial = FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/M_BloodDrop.M_BloodDrop"));
	BloodMistMaterial = FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/M_BloodMist.M_BloodMist"));
	BloodStainMaterial = FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/M_BloodStain.M_BloodStain"));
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
	WeaponSwitchSound = Sound(TEXT("S_WeaponSwitch"));
	LauncherFireSound = Sound(TEXT("S_LauncherFire"));
	LauncherReloadSound = Sound(TEXT("S_LauncherReload"));
	LauncherPickupSound = Sound(TEXT("S_LauncherPickup"));
	RocketFlightSound = Sound(TEXT("S_RocketFlight"));
	RocketExplosionSound = Sound(TEXT("S_RocketExplosion"));
	MeleeSwingSound = Sound(TEXT("S_MeleeSwing"));
	MeleeHitSound = Sound(TEXT("S_MeleeHit"));
	LowShieldWarningSound = Sound(TEXT("S_LowShieldBeep"));
	ShieldRechargeSound = Sound(TEXT("S_ShieldRecharge"));
	LobbyJoinSound = Sound(TEXT("S_LobbyJoin"));
	LobbyReadySound = Sound(TEXT("S_LobbyReady"));
	MenuMusic = Sound(TEXT("S_MenuMusic"));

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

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

	FSoftObjectPath AudioPath(const FString& Name)
	{
		return FSoftObjectPath(FString::Printf(TEXT("/Game/SweepSnipe/Audio/%s.%s"), *Name, *Name));
	}

	/** Heard all the time from each of these places, and from the same ones turned half round, as the maps are: neither end gets more noise. */
	FAmbientSource MakeLoop(const TCHAR* Sound, float Volume, TConstArrayView<FVector> Places)
	{
		FAmbientSource Source;
		Source.Sounds = { AudioPath(Sound) };
		Source.Volume = Volume;
		for (const FVector& Place : Places)
		{
			Source.Places.Add(Place);
			Source.Places.Add(FVector(-Place.X, -Place.Y, Place.Z));
		}
		return Source;
	}

	/** Sounds <Name>1 to <Name><Variants>, now and then from one of these places. */
	FAmbientSource MakeOccasional(const TCHAR* Name, int32 Variants, float Volume, float MinWaitSeconds, float MaxWaitSeconds, TConstArrayView<FVector> Places)
	{
		FAmbientSource Source;
		for (int32 Index = 1; Index <= Variants; ++Index)
		{
			Source.Sounds.Add(AudioPath(FString::Printf(TEXT("%s%d"), Name, Index)));
		}
		Source.Places = Places;
		Source.Volume = Volume;
		Source.MinWaitSeconds = MinWaitSeconds;
		Source.MaxWaitSeconds = MaxWaitSeconds;
		return Source;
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
		MakeMap(TEXT("/Game/Maps/Ropeway.Ropeway"), NSLOCTEXT("SweepSnipeMaps", "Ropeway", "Ropeway"), NSLOCTEXT("SweepSnipeMaps", "RopewayDetail", "An old cableway over a sea of cloud. Don't fall"),
			FVector(-5400.0, -4600.0, 1900.0), FRotator(-14.0, 33.0, 0.0)),
		MakeMap(TEXT("/Game/Maps/Spillway.Spillway"), NSLOCTEXT("SweepSnipeMaps", "Spillway", "Spillway"), NSLOCTEXT("SweepSnipeMaps", "SpillwayDetail", "A reservoir's great drains. The vents throw you over them"),
			FVector(-4600.0, -4400.0, 1900.0), FRotator(-16.0, 42.0, 0.0)),
	};

	// Where things are comes from etc/art/<map>/<Map>.json, whose +Y is Unreal's -Y.
	FPlayableMap& Drydock = Maps[0];
	Drydock.AmbienceBed = AudioPath(TEXT("S_DrydockBed"));
	Drydock.Reverb = { 3.5f, 0.03f, 0.8f, 0.9f, 0.65f }; // A great steel hall.
	Drydock.Ambience = {
		// The slip: the trench under the hull.
		MakeLoop(TEXT("S_DrydockWater"), 1.f, { FVector(-1800.0, 0.0, -240.0) }),
		// The workshops' strip lights.
		MakeLoop(TEXT("S_DrydockLamp"), 1.f, { FVector(-3200.0, 2350.0, 372.0), FVector(-2000.0, 2350.0, 372.0) }),
		MakeOccasional(TEXT("S_DrydockDrip"), 4, 0.25f, 4.f, 14.f, { FVector(-2600.0, 150.0, -240.0), FVector(2600.0, -150.0, -240.0), FVector(-700.0, -200.0, -240.0), FVector(700.0, 200.0, -240.0) }),
		// The travelling crane, over the hall at one end.
		MakeOccasional(TEXT("S_DrydockChain"), 3, 0.2f, 25.f, 70.f, { FVector(-2100.0, 600.0, 850.0), FVector(-2100.0, -900.0, 850.0) }),
		// The hull on its blocks.
		MakeOccasional(TEXT("S_DrydockCreak"), 3, 0.3f, 30.f, 90.f, { FVector(0.0, 900.0, 600.0), FVector(0.0, -900.0, 600.0), FVector(0.0, 0.0, 150.0) }),
	};
	FPlayableMap& Farfield = Maps[1];
	Farfield.AmbienceBed = AudioPath(TEXT("S_FarfieldBed"));
	Farfield.Reverb = { 1.f, 0.22f, 0.6f, 0.6f, 0.4f }; // Hills, far off and soft.
	Farfield.Ambience = {
		// Stands of larch: above the bench, and beside the gallery and the station.
		MakeLoop(TEXT("S_FarfieldLarch"), 1.f, { FVector(-4800.0, -4050.0, 1100.0), FVector(-1250.0, -4200.0, 900.0), FVector(-4100.0, 2800.0, 500.0), FVector(-5600.0, -1650.0, 700.0) }),
		// The great dish, round its rim.
		MakeLoop(TEXT("S_FarfieldDish"), 1.f, { FVector(-1500.0, 0.0, 50.0) }),
		// The control rooms and the cable galleries, where the lights are still on.
		MakeLoop(TEXT("S_FarfieldHum"), 1.f, { FVector(-7100.0, 0.0, 550.0), FVector(-3250.0, 3600.0, 200.0) }),
		// The dish and the two big antennas.
		MakeOccasional(TEXT("S_FarfieldGroan"), 3, 0.3f, 30.f, 90.f, { FVector(0.0, 0.0, -300.0), FVector(-6700.0, 2300.0, 900.0), FVector(6700.0, -2300.0, 900.0) }),
		// The small masts.
		MakeOccasional(TEXT("S_FarfieldWire"), 2, 0.12f, 20.f, 60.f, { FVector(-4400.0, 1300.0, 500.0), FVector(4400.0, -1300.0, 500.0), FVector(-3800.0, -900.0, 450.0), FVector(3800.0, 900.0, 450.0) }),
	};

	FPlayableMap& Ropeway = Maps[2];
	Ropeway.AmbienceBed = AudioPath(TEXT("S_RopewayBed"));
	Ropeway.Reverb = { 0.3f, 0.28f, 0.6f, 0.5f, 0.3f }; // Next to nothing to come back from.
	Ropeway.Ambience = {
		// The rope running over the towers' rollers, beside each footbridge.
		MakeLoop(TEXT("S_RopewayRope"), 1.f, { FVector(-1200.0, 2650.0, 1200.0), FVector(1200.0, 2650.0, 1200.0) }),
		// The great wheels in the winding houses, still turning over somewhere below.
		MakeLoop(TEXT("S_RopewayWheel"), 1.f, { FVector(-4270.0, 200.0, 185.0) }),
		// The towers in the wind.
		MakeOccasional(TEXT("S_RopewayGroan"), 3, 0.3f, 30.f, 90.f, { FVector(-1200.0, 2700.0, 0.0), FVector(1200.0, -2700.0, 0.0), FVector(1200.0, 2700.0, 0.0), FVector(-1200.0, -2700.0, 0.0) }),
		// The ropes.
		MakeOccasional(TEXT("S_RopewayWire"), 2, 0.12f, 20.f, 60.f, { FVector(-1200.0, 0.0, 300.0), FVector(1200.0, 0.0, 300.0) }),
	};

	FPlayableMap& Spillway = Maps[3];
	Spillway.AmbienceBed = AudioPath(TEXT("S_SpillwayBed"));
	Spillway.Reverb = { 2.5f, 0.12f, 1.f, 0.9f, 0.5f }; // A gorge of rock and concrete.
	// On the pools at the bottom of the drains (POOL_Z in create_spillway.py), under every walkway.
	FMapEffect& DrainFroth = Spillway.Effects.AddDefaulted_GetRef();
	DrainFroth.Effect = FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/NS_DrainFroth.NS_DrainFroth"));
	DrainFroth.Places = { FVector(-1900.0, 1300.0, -2100.0), FVector(1900.0, -1300.0, -2100.0) };
	Spillway.Ambience = {
		// Water going down the drains.
		MakeLoop(TEXT("S_SpillwayFalls"), 1.f, { FVector(-1900.0, 1300.0, -1100.0) }),
		// The vents between throws: the one to the tower's roof, and the one to the far valve platform.
		MakeLoop(TEXT("S_SpillwayVent"), 1.f, { FVector(-1298.0, 440.0, -380.0), FVector(-991.0, 1825.0, -380.0) }),
		// The gates and the tower, under the water's weight.
		MakeOccasional(TEXT("S_SpillwayGroan"), 3, 0.3f, 30.f, 90.f, { FVector(0.0, 0.0, -700.0), FVector(-3600.0, 1300.0, -600.0), FVector(3600.0, -1300.0, -600.0) }),
	};

	CharacterMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Characters/SKM_Soldier.SKM_Soldier"));
	const FLinearColor Bone(0.36f, 0.33f, 0.275f);
	TeamColors = {
		{ FLinearColor(0.42f, 0.035f, 0.025f), Bone, FLinearColor(0.045f, 0.01f, 0.01f), FLinearColor(1.f, 0.06f, 0.03f) },
		{ FLinearColor(0.03f, 0.12f, 0.45f), Bone, FLinearColor(0.008f, 0.015f, 0.05f), FLinearColor(0.05f, 0.3f, 1.f) },
	};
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
	LauncherSleeveMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/SM_Launcher_Sleeve.SM_Launcher_Sleeve"));
	LauncherTrayMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/SM_Launcher_Tray.SM_Launcher_Tray"));
	LauncherRocketMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/SM_Launcher_Rocket.SM_Launcher_Rocket"));
	RocketMesh = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/SM_Rocket.SM_Rocket"));
	GrenadeSmokeMaterial = FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/M_PlasmaSmoke.M_PlasmaSmoke"));
	ShieldHitEffect = FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/NS_ShieldHit.NS_ShieldHit"));
	ShieldBreakEffect = FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/NS_ShieldBreak.NS_ShieldBreak"));
	VentSprayEffect = FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/NS_VentSpray.NS_VentSpray"));
	BloodDropMaterial = FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/M_BloodDrop.M_BloodDrop"));
	BloodMistMaterial = FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/M_BloodMist.M_BloodMist"));
	BloodStainMaterial = FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/M_BloodStain.M_BloodStain"));
	ScopeScreenMaterial = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/M_RifleScreen.M_RifleScreen"));
	ScopeThermalMaterial = FSoftObjectPath(TEXT("/Game/SweepSnipe/Weapons/M_ThermalFeed.M_ThermalFeed"));

	auto Sound = [](const TCHAR* Name) { return AudioPath(Name); };
	FireSounds = { Sound(TEXT("MS_RifleReport")) };
	CycleSounds = { Sound(TEXT("MS_RifleCycle")) };
	BulletImpacts = {
		{ ESurface::Stone, { FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/NS_BulletImpact.NS_BulletImpact")), { Sound(TEXT("MS_WorldImpact")) }, FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/M_BulletMark.M_BulletMark")), 1.f } },
		{ ESurface::Metal, { FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/NS_ImpactMetal.NS_ImpactMetal")), { Sound(TEXT("MS_ImpactMetal")) }, FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/M_BulletMarkMetal.M_BulletMarkMetal")), 0.9f } },
		{ ESurface::Wood, { FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/NS_ImpactWood.NS_ImpactWood")), { Sound(TEXT("MS_ImpactWood")) }, FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/M_BulletMarkWood.M_BulletMarkWood")), 1.f } },
		{ ESurface::Earth, { FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/NS_ImpactEarth.NS_ImpactEarth")), { Sound(TEXT("MS_ImpactEarth")) }, FSoftObjectPath(TEXT("/Game/SweepSnipe/Effects/M_BulletMarkEarth.M_BulletMarkEarth")), 1.6f } },
	};
	for (int32 Index = 1; Index <= 4; ++Index)
	{
		ShieldHitSounds.Add(Sound(*FString::Printf(TEXT("S_ShieldHit%d"), Index)));
	}
	DryFireSound = Sound(TEXT("S_RifleDryFire"));
	for (int32 Index = 1; Index <= 6; ++Index)
	{
		DeathCrySounds.Add(Sound(*FString::Printf(TEXT("S_DeathCry%d"), Index)));
		BodyThudSounds.Add(Sound(*FString::Printf(TEXT("S_BodyThud%d"), Index)));
	}
	Footsteps = {
		{ ESurface::Stone, { { Sound(TEXT("MS_Footstep")) } } },
		{ ESurface::Metal, { { Sound(TEXT("MS_FootstepMetal")) } } },
		{ ESurface::Wood, { { Sound(TEXT("MS_FootstepWood")) } } },
		{ ESurface::Earth, { { Sound(TEXT("MS_FootstepEarth")) } } },
	};
	for (int32 Index = 1; Index <= 3; ++Index)
	{
		FallScreamSounds.Add(Sound(*FString::Printf(TEXT("S_FallScream%d"), Index)));
	}
	VentSound = Sound(TEXT("S_VentThrow"));
	CasingBounceSound = Sound(TEXT("S_CasingBounce"));
	ZoomInSound = Sound(TEXT("S_ZoomIn"));
	ZoomOutSound = Sound(TEXT("S_ZoomOut"));
	ReloadSound = Sound(TEXT("S_RifleReload"));
	NearMissSound = Sound(TEXT("MS_NearMiss"));
	RicochetSound = Sound(TEXT("MS_Ricochet"));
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
	LauncherLoadSound = Sound(TEXT("S_LauncherLoad"));
	LauncherFeedSound = Sound(TEXT("S_LauncherFeed"));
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
	CountdownCue = Sound(TEXT("S_CueCountdown"));
	MatchPointCue = Sound(TEXT("S_CueMatchPoint"));
	VictoryCue = Sound(TEXT("S_CueVictory"));
	DefeatCue = Sound(TEXT("S_CueDefeat"));
	for (const EAnnouncement What : TEnumRange<EAnnouncement>())
	{
		const FString Name = StaticEnum<EAnnouncement>()->GetNameStringByValue(int64(What));
		const int32 Takes = What == EAnnouncement::StuckKill ? 4 : 2;
		for (int32 Take = 1; Take <= Takes; ++Take)
		{
			AnnouncerLines.FindOrAdd(What).Sounds.Add(Sound(*FString::Printf(TEXT("S_Announcer%s%d"), *Name, Take)));
		}
	}

	// Fitted to SKM_Soldier's armor on the UE5 mannequin's skeleton, over its animations: when the model changes, fit these to it again.
	// Fingers, the aerial and the backpack stick out. Tune with ss.Debug.Sections. Overridden by DefaultGame.ini when present.
	DamageSections = {
		MakeSection(TEXT("Head"), EDamageSection::Head, TEXT("head"), FVector(5.5f, 2.6f, 0.f), NAME_None, FVector(11.5f, 2.3f, 0.f), 14.f),
		MakeSection(TEXT("Neck"), EDamageSection::Body, TEXT("neck_01"), FVector::ZeroVector, TEXT("head"), FVector::ZeroVector, 7.f),
		MakeSection(TEXT("Torso"), EDamageSection::Body, TEXT("pelvis"), FVector::ZeroVector, TEXT("spine_05"), FVector(5.f, 0.f, 0.f), 18.f),
		MakeSection(TEXT("ShoulderL"), EDamageSection::Limb, TEXT("upperarm_l"), FVector(-1.f, -0.5f, 1.f), NAME_None, FVector(5.f, 1.5f, 1.5f), 11.5f),
		MakeSection(TEXT("UpperArmL"), EDamageSection::Limb, TEXT("upperarm_l"), FVector(11.5f, 1.5f, 2.f), TEXT("lowerarm_l"), FVector(-0.5f, 1.f, 0.f), 7.f),
		MakeSection(TEXT("LowerArmL"), EDamageSection::Limb, TEXT("lowerarm_l"), FVector(-0.5f, -1.f, 0.5f), TEXT("hand_l"), FVector(-1.5f, 0.5f, -0.5f), 6.5f),
		MakeSection(TEXT("ShoulderR"), EDamageSection::Limb, TEXT("upperarm_r"), FVector(1.f, 0.f, -2.f), NAME_None, FVector(-8.5f, -0.5f, -1.f), 9.f),
		MakeSection(TEXT("UpperArmR"), EDamageSection::Limb, TEXT("upperarm_r"), FVector(-11.5f, -1.5f, -2.f), TEXT("lowerarm_r"), FVector(0.5f, -1.f, 0.f), 7.f),
		MakeSection(TEXT("LowerArmR"), EDamageSection::Limb, TEXT("lowerarm_r"), FVector(0.5f, 1.f, -0.5f), TEXT("hand_r"), FVector(1.5f, -0.5f, 0.5f), 6.5f),
		MakeSection(TEXT("ThighL"), EDamageSection::Limb, TEXT("thigh_l"), FVector(-3.5f, -0.5f, -1.f), TEXT("calf_l"), FVector(4.f, 2.f, -0.5f), 11.f),
		MakeSection(TEXT("CalfL"), EDamageSection::Limb, TEXT("calf_l"), FVector(0.f, 1.5f, 0.f), TEXT("foot_l"), FVector(7.f, -2.f, 0.5f), 9.f),
		MakeSection(TEXT("FootL"), EDamageSection::Limb, TEXT("foot_l"), FVector(-3.5f, -4.f, 0.f), TEXT("ball_l"), FVector(7.5f, -1.f, 0.5f), 6.f),
		MakeSection(TEXT("ThighR"), EDamageSection::Limb, TEXT("thigh_r"), FVector(3.5f, 0.5f, 1.f), TEXT("calf_r"), FVector(-4.f, -2.f, 0.5f), 11.f),
		MakeSection(TEXT("CalfR"), EDamageSection::Limb, TEXT("calf_r"), FVector(0.f, -1.5f, 0.f), TEXT("foot_r"), FVector(-7.f, 2.f, -0.5f), 9.f),
		MakeSection(TEXT("FootR"), EDamageSection::Limb, TEXT("foot_r"), FVector(3.5f, 4.f, 0.f), TEXT("ball_r"), FVector(-7.5f, 1.f, -0.5f), 6.f),
	};
}

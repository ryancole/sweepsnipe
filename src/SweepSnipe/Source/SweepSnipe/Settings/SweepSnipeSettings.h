// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "UObject/SoftObjectPtr.h"
#include "SweepSnipeSettings.generated.h"

/** Which kind of damage section a capsule is. Damage depends only on this. */
UENUM(BlueprintType)
enum class EDamageSection : uint8
{
	None,
	Head,
	Body,
	Limb,
};

/**
 * One damage section: a capsule between two points. Each point is a bone (or the actor root when the bone is None)
 * plus an offset in that bone's space. A sphere is a capsule whose two points coincide.
 */
USTRUCT(BlueprintType)
struct FDamageSectionDef
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Section")
	FName Name;

	UPROPERTY(EditAnywhere, Category = "Section")
	EDamageSection Type = EDamageSection::Body;

	/** Bone the first end follows; None means the actor's root. */
	UPROPERTY(EditAnywhere, Category = "Section")
	FName BoneA;

	/** Offset of the first end in BoneA's space (cm). */
	UPROPERTY(EditAnywhere, Category = "Section")
	FVector OffsetA = FVector::ZeroVector;

	/** Bone the second end follows; None means the same as BoneA. */
	UPROPERTY(EditAnywhere, Category = "Section")
	FName BoneB;

	/** Offset of the second end in BoneB's space (cm). */
	UPROPERTY(EditAnywhere, Category = "Section")
	FVector OffsetB = FVector::ZeroVector;

	/** Capsule radius (cm). */
	UPROPERTY(EditAnywhere, Category = "Section", meta = (ClampMin = "0.1", Units = "cm"))
	float Radius = 10.f;
};

/** How well a bot plays. */
UENUM(BlueprintType)
enum class EBotDifficulty : uint8
{
	Easy,
	Normal,
	Hard,
};

/** What makes one bot better than another. Angles are as seen unscoped; zooming in makes them that many times smaller. */
USTRUCT(BlueprintType)
struct FBotSkill
{
	GENERATED_BODY()

	/** To notice someone who comes into view nearby. Longer the further away they are. */
	UPROPERTY(EditAnywhere, Category = "Bot", meta = (ClampMin = "0", Units = "s"))
	float ReactionSeconds = 0.35f;

	/** Spent lining up each shot, give or take. */
	UPROPERTY(EditAnywhere, Category = "Bot", meta = (ClampMin = "0", Units = "s"))
	float AimSeconds = 0.5f;

	/** How far off its aim usually is. */
	UPROPERTY(EditAnywhere, Category = "Bot", meta = (ClampMin = "0", Units = "deg"))
	float AimErrorDegrees = 1.2f;

	/** How far it drags the reticle in the one simulation tick a shot sweeps over. */
	UPROPERTY(EditAnywhere, Category = "Bot", meta = (ClampMin = "0", Units = "deg"))
	float SweepDegrees = 3.f;

	/** How far off it is in pressing the trigger as the reticle crosses the target. */
	UPROPERTY(EditAnywhere, Category = "Bot", meta = (ClampMin = "0", Units = "s"))
	float TimingErrorSeconds = 0.012f;

	/** Its view turns no faster than this. */
	UPROPERTY(EditAnywhere, Category = "Bot", meta = (ClampMin = "1", Units = "deg/s"))
	float TurnDegreesPerSecond = 400.f;

	/** It aims by where a target was this long ago and how it was moving, so changing direction throws it off. */
	UPROPERTY(EditAnywhere, Category = "Bot", meta = (ClampMin = "0", Units = "s"))
	float TrackingLagSeconds = 0.13f;

	/** Of throwing a grenade when it thinks of it and someone is in range. */
	UPROPERTY(EditAnywhere, Category = "Bot", meta = (ClampMin = "0", ClampMax = "1"))
	float GrenadeChance = 0.4f;

	/** To think of a melee once someone is close enough for one. */
	UPROPERTY(EditAnywhere, Category = "Bot", meta = (ClampMin = "0", Units = "s"))
	float MeleeReactionSeconds = 0.35f;
};

/** A level the main menu offers. */
USTRUCT(BlueprintType)
struct FPlayableMap
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Map")
	FText DisplayName;

	UPROPERTY(EditAnywhere, Category = "Map")
	FText Description;

	UPROPERTY(EditAnywhere, Category = "Map", meta = (AllowedClasses = "/Script/Engine.World"))
	FSoftObjectPath Map;
};

/**
 * All gameplay tuning for Sweep Snipe. Speeds and ranges are in Halo world units (wu), converted with CmPerWorldUnit.
 * Lives in Config/DefaultGame.ini under [/Script/SweepSnipe.SweepSnipeSettings].
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Sweep Snipe"))
class SWEEPSNIPE_API USweepSnipeSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	USweepSnipeSettings();

	static const USweepSnipeSettings& Get() { return *GetDefault<USweepSnipeSettings>(); }

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	// ---- Simulation ----

	/** Weapon simulation rate. One tick is the sweep window. */
	UPROPERTY(Config, EditAnywhere, Category = "Simulation", meta = (ClampMin = "1", ClampMax = "240", Units = "Hz"))
	float SimTickRateHz = 30.f;

	/** Centimetres per Halo world unit. 304.8 cm means 1 wu = 10 ft. */
	UPROPERTY(Config, EditAnywhere, Category = "Simulation", meta = (ClampMin = "0.01", Units = "cm"))
	float CmPerWorldUnit = 304.8f;

	// ---- Rifle: ballistics ----

	/** Shots resolve instantly (and sweep) out to this distance; beyond it the bullet is a projectile. */
	UPROPERTY(Config, EditAnywhere, Category = "Rifle|Ballistics", meta = (ClampMin = "0"))
	float HitscanRangeWU = 80.f;

	/** Projectile speed past the hitscan range, in wu per second. */
	UPROPERTY(Config, EditAnywhere, Category = "Rifle|Ballistics", meta = (ClampMin = "1"))
	float ProjectileSpeedWU = 1200.f;

	/** Total distance a bullet can travel, hitscan segment and bounces included. */
	UPROPERTY(Config, EditAnywhere, Category = "Rifle|Ballistics", meta = (ClampMin = "1"))
	float MaxRangeWU = 500.f;

	// ---- Rifle: handling ----

	UPROPERTY(Config, EditAnywhere, Category = "Rifle|Handling", meta = (ClampMin = "1"))
	int32 MagazineSize = 4;

	UPROPERTY(Config, EditAnywhere, Category = "Rifle|Handling", meta = (ClampMin = "0"))
	int32 MaxReserveAmmo = 20;

	/** Minimum time between shots (semi-automatic). */
	UPROPERTY(Config, EditAnywhere, Category = "Rifle|Handling", meta = (ClampMin = "0", Units = "s"))
	float FireIntervalSeconds = 0.7f;

	/** No firing or zooming for this long. The first-person reload animation stretches to fit; its sound is made for 1.3 s. */
	UPROPERTY(Config, EditAnywhere, Category = "Rifle|Handling", meta = (ClampMin = "0", Units = "s"))
	float ReloadSeconds = 1.3f;

	/** Zoom magnifications, cycled by the zoom input after unscoped. */
	UPROPERTY(Config, EditAnywhere, Category = "Rifle|Handling")
	TArray<float> ZoomLevels;

	/** Horizontal field of view unscoped; zoomed FOV is derived from it and the magnification. */
	UPROPERTY(Config, EditAnywhere, Category = "Rifle|Handling", meta = (ClampMin = "10", ClampMax = "170", Units = "deg"))
	float BaseFieldOfView = 90.f;

	/** Maximum angle a shot leaves off the aim direction when unscoped. */
	UPROPERTY(Config, EditAnywhere, Category = "Rifle|Handling", meta = (ClampMin = "0", Units = "deg"))
	float SpreadUnscopedDegrees = 0.5f;

	UPROPERTY(Config, EditAnywhere, Category = "Rifle|Handling", meta = (ClampMin = "0", Units = "deg"))
	float SpreadScopedDegrees = 0.f;

	/** Pitch kick applied to the view after each shot. */
	UPROPERTY(Config, EditAnywhere, Category = "Rifle|Handling", meta = (Units = "deg"))
	float RecoilDegrees = 0.5f;

	// ---- Sticky grenades ----
	// They stick to players and dummies and bounce off everything else. Fuse and radii follow Halo 3's plasma grenade;
	// throwing and bouncing are initial values, to tune by feel.

	/** Grenades carried after spawning. */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "0"))
	int32 GrenadesAtSpawn = 2;

	/** The most a player can carry; pickups are left on the ground beyond this. */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "0"))
	int32 MaxGrenades = 2;

	/** Before a pickup that was taken comes back. A pickup can have its own time, and all come back for a duel's next match. */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "0", Units = "s"))
	float GrenadePickupRespawnSeconds = 30.f;

	/** A pickup is taken when a player's middle is within this distance of it, measured along the ground. */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "0", Units = "cm"))
	float GrenadePickupReachCm = 80.f;

	/** From sticking or coming to rest to the explosion. */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "0", Units = "s"))
	float GrenadeFuseSeconds = 3.f;

	/** A grenade that hasn't stuck or stopped after this long lights its fuse anyway. */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "0", Units = "s"))
	float GrenadeMaxFlightSeconds = 8.f;

	/** Kills anyone this close who isn't behind cover: 1.3 wu is 3.96 m. */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "0"))
	float GrenadeKillRadiusWU = 1.3f;

	/** Damage falls to nothing here: 4.23 wu is 12.9 m. */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "0"))
	float GrenadeDamageRadiusWU = 4.23f;

	/** Damage just outside the kill radius, falling linearly from there. Default 115 is a full shield plus full health. */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "0"))
	float GrenadeMaxDamage = 115.f;

	/** Hands busy: no firing, zooming or reloading for this long after pressing the key. */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "0", Units = "s"))
	float GrenadeThrowSeconds = 0.8f;

	/** From pressing the key to the grenade leaving the hand. Hides up to this much network round trip. */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "0", Units = "s"))
	float GrenadeReleaseSeconds = 0.25f;

	/** Throw speed, in wu per second. */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "0"))
	float GrenadeThrowSpeedWU = 7.f;

	/** Thrown this far above the aim. */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "0", ClampMax = "45", Units = "deg"))
	float GrenadeThrowPitchDegrees = 5.f;

	/** Downward acceleration (cm/s^2). */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "0"))
	float GrenadeGravity = 980.f;

	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "1", Units = "cm"))
	float GrenadeRadiusCm = 6.f;

	/** Fraction of the speed into a surface kept when bouncing off it. */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "0", ClampMax = "1"))
	float GrenadeBounciness = 0.35f;

	/** Fraction of the speed along a surface lost per bounce, and per tick while sliding. */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "0", ClampMax = "1"))
	float GrenadeFriction = 0.3f;

	/** In flight, a grenade passing this close to a player bends toward them. */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "0"))
	float GrenadeMagnetismRangeWU = 0.5f;

	/** How sharply it bends. 0 turns the magnetism off. */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "0"))
	float GrenadeMagnetismDegreesPerSecond = 90.f;

	/** Of the core's light, the wisps and the explosion. The shell's own blue is in its material. */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades")
	FLinearColor GrenadeColor = FLinearColor(0.02f, 0.14f, 1.f);

	/** How long the explosion's smoke takes to clear. It hides whatever is behind it, for both players. */
	UPROPERTY(Config, EditAnywhere, Category = "Grenades", meta = (ClampMin = "0.1", Units = "s"))
	float GrenadeSmokeSeconds = 1.8f;

	// ---- Melee ----
	// A blow with the rifle's stock. The damage is Halo 3's; reach, lunge and timing are initial values, to tune by feel.

	/** Halo 3's figure for a gun's melee. A full shield takes the first blow, and the second kills; so does the first on anyone without a shield. */
	UPROPERTY(Config, EditAnywhere, Category = "Melee", meta = (ClampMin = "0"))
	float MeleeDamage = 70.f;

	/** Hands busy: from pressing the key until the rifle can be used, or swung, again. */
	UPROPERTY(Config, EditAnywhere, Category = "Melee", meta = (ClampMin = "0.05", Units = "s"))
	float MeleeSeconds = 0.9f;

	/** From pressing the key to the blow landing. The lunge happens in this time. */
	UPROPERTY(Config, EditAnywhere, Category = "Melee", meta = (ClampMin = "0.01", Units = "s"))
	float MeleeHitSeconds = 0.2f;

	/** How far from the eye it lands. */
	UPROPERTY(Config, EditAnywhere, Category = "Melee", meta = (ClampMin = "0"))
	float MeleeReachWU = 0.5f;

	/** How far to either side of the aim it lands. */
	UPROPERTY(Config, EditAnywhere, Category = "Melee", meta = (ClampMin = "0", ClampMax = "90", Units = "deg"))
	float MeleeAngleDegrees = 35.f;

	/** The attacker lunges at someone this near the eye. */
	UPROPERTY(Config, EditAnywhere, Category = "Melee", meta = (ClampMin = "0"))
	float MeleeLungeRangeWU = 1.2f;

	/** And this close to the aim. */
	UPROPERTY(Config, EditAnywhere, Category = "Melee", meta = (ClampMin = "0", ClampMax = "90", Units = "deg"))
	float MeleeLungeAngleDegrees = 12.f;

	/** Fast enough to cover the lunge's range before the blow lands. */
	UPROPERTY(Config, EditAnywhere, Category = "Melee", meta = (ClampMin = "0", Units = "cm/s"))
	float MeleeLungeSpeed = 1500.f;

	/** A blow going within this angle of the way its victim faces is from behind, and kills through any shield. */
	UPROPERTY(Config, EditAnywhere, Category = "Melee", meta = (ClampMin = "0", ClampMax = "180", Units = "deg"))
	float MeleeBehindAngleDegrees = 60.f;

	// ---- Input ----

	/** Degrees of view rotation per mouse count. No cap: one tick bounds how far a sweep reaches. */
	UPROPERTY(Config, EditAnywhere, Category = "Input", meta = (ClampMin = "0.0001"))
	float MouseSensitivity = 0.07f;

	/** Divide mouse sensitivity by the zoom magnification when scoped. */
	UPROPERTY(Config, EditAnywhere, Category = "Input")
	bool bScaleSensitivityWithZoom = true;

	// ---- Damage ----

	/** Damage of a body hit. Default 60 meets the tuning target: two body shots kill 70 shield + 45 health. */
	UPROPERTY(Config, EditAnywhere, Category = "Damage", meta = (ClampMin = "0"))
	float BodyDamage = 60.f;

	/** Damage of a limb hit (less than body). */
	UPROPERTY(Config, EditAnywhere, Category = "Damage", meta = (ClampMin = "0"))
	float LimbDamage = 40.f;

	/** Multiplier on damage that lands on shields. Halopedia lists 0.5x for the sniper; 1.0 meets the tuning target. */
	UPROPERTY(Config, EditAnywhere, Category = "Damage", meta = (ClampMin = "0"))
	float ShieldDamageMultiplier = 1.f;

	/** Headshots kill outright, shields or not. */
	UPROPERTY(Config, EditAnywhere, Category = "Damage")
	bool bHeadshotKills = true;

	/** Halopedia's reference figure (80, 0.5x vs shields). Kept for comparison; not used by the damage model. */
	UPROPERTY(Config, EditAnywhere, Category = "Damage|Reference")
	float ReferenceDamage = 80.f;

	UPROPERTY(Config, EditAnywhere, Category = "Damage|Reference")
	float ReferenceShieldMultiplier = 0.5f;

	// ---- Shields and health ----

	UPROPERTY(Config, EditAnywhere, Category = "Vitals", meta = (ClampMin = "0"))
	float MaxShield = 70.f;

	UPROPERTY(Config, EditAnywhere, Category = "Vitals", meta = (ClampMin = "1"))
	float MaxHealth = 45.f;

	UPROPERTY(Config, EditAnywhere, Category = "Vitals", meta = (ClampMin = "0", Units = "s"))
	float ShieldRegenDelaySeconds = 5.f;

	/** Shield points per second. */
	UPROPERTY(Config, EditAnywhere, Category = "Vitals", meta = (ClampMin = "0"))
	float ShieldRegenRate = 40.f;

	UPROPERTY(Config, EditAnywhere, Category = "Vitals", meta = (ClampMin = "0", Units = "s"))
	float HealthRegenDelaySeconds = 10.f;

	/** Health points per second. */
	UPROPERTY(Config, EditAnywhere, Category = "Vitals", meta = (ClampMin = "0"))
	float HealthRegenRate = 9.f;

	/** Time before a dead player or dummy comes back. Halo 3's, which the spawn weights are made for. */
	UPROPERTY(Config, EditAnywhere, Category = "Vitals", meta = (ClampMin = "0", Units = "s"))
	float RespawnSeconds = 5.f;

	// ---- Spawning ----
	// Which respawn point a player gets: the one with the most weight. Halo 3's figures as measured by players; see
	// etc/design/spawning.md.

	/** The distances below are in tiles of the grid they were measured on. How big one is, is an estimate. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning", meta = (ClampMin = "0.01"))
	float SpawnTileWU = 2.f;

	/** Every respawn point's weight before anything else. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning")
	float SpawnBaseWeight = 1000.f;

	/** Added for each opponent near the point lately. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning")
	float SpawnEnemyWeight = -500.f;

	/** Added for each teammate near the point lately. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning")
	float SpawnAllyWeight = 500.f;

	/** Added for each recent death near the point, the player's own or a teammate's. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning")
	float SpawnDeathWeight = -700.f;

	/** How much of a death's weight is gone per second. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning", meta = (ClampMin = "0"))
	float SpawnDeathRecoveryPerSecond = 100.f;

	/** How long having been near a point counts. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning", meta = (ClampMin = "0", Units = "s"))
	float SpawnMemorySeconds = 7.f;

	/** Within this many tiles a player's weight counts in full... */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning", meta = (ClampMin = "0"))
	float SpawnPlayerFullTiles = 1.f;

	/** ...and it falls evenly to nothing at this many. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning", meta = (ClampMin = "0"))
	float SpawnPlayerZeroTiles = 6.f;

	/** The same for a death. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning", meta = (ClampMin = "0"))
	float SpawnDeathFullTiles = 2.5f;

	UPROPERTY(Config, EditAnywhere, Category = "Spawning", meta = (ClampMin = "0"))
	float SpawnDeathZeroTiles = 6.f;

	// ---- Corpses ----
	// The ragdoll left by a dead player or dummy; cosmetic. Initial values, to tune by eye.

	/** How long a corpse stays, including after its player has respawned. 0 leaves none. */
	UPROPERTY(Config, EditAnywhere, Category = "Corpses", meta = (ClampMin = "0", Units = "s"))
	float CorpseSeconds = 10.f;

	/** Speed the killing hit adds to the whole body, along the bullet's flight or away from the explosion. */
	UPROPERTY(Config, EditAnywhere, Category = "Corpses", meta = (ClampMin = "0", Units = "cm/s"))
	float CorpsePushSpeed = 350.f;

	/** Upward speed the killing hit adds as well, so the body leaves the ground instead of friction stopping it at once. */
	UPROPERTY(Config, EditAnywhere, Category = "Corpses", meta = (ClampMin = "0", Units = "cm/s"))
	float CorpseLiftSpeed = 180.f;

	/** Extra speed for the part of the body that was hit. */
	UPROPERTY(Config, EditAnywhere, Category = "Corpses", meta = (ClampMin = "0", Units = "cm/s"))
	float CorpseHitSpeed = 600.f;

	/** Speed a later bullet gives the body part, or the dropped rifle, that it passes through. The rest of the body gets less. */
	UPROPERTY(Config, EditAnywhere, Category = "Corpses", meta = (ClampMin = "0", Units = "cm/s"))
	float CorpseShotSpeed = 500.f;

	// ---- Spent casings ----
	// Thrown out of the rifle after each shot; cosmetic. Initial values, to tune by eye.

	/** How long a casing stays. 0 ejects none. */
	UPROPERTY(Config, EditAnywhere, Category = "Casings", meta = (ClampMin = "0", Units = "s"))
	float CasingSeconds = 12.f;

	/** Delay from the shot to the bolt opening: the casing comes out and the cycle sound plays. */
	UPROPERTY(Config, EditAnywhere, Category = "Casings", meta = (ClampMin = "0", Units = "s"))
	float CycleDelaySeconds = 0.3f;

	/** How a casing leaves the rifle: toward the muzzle, to the right and up (cm/s), on top of the shooter's own movement. High enough for the shooter to see it over the scope. */
	UPROPERTY(Config, EditAnywhere, Category = "Casings")
	FVector CasingEjectVelocity = FVector(60.f, 120.f, 280.f);

	/** Speed a casing tumbles at. */
	UPROPERTY(Config, EditAnywhere, Category = "Casings", meta = (ClampMin = "0", Units = "deg/s"))
	float CasingSpinDegrees = 900.f;

	/** How much each casing's throw and tumble vary either way. */
	UPROPERTY(Config, EditAnywhere, Category = "Casings", meta = (ClampMin = "0", ClampMax = "1"))
	float CasingVariation = 0.2f;

	// ---- Bullet marks ----
	// Left where a bullet hits or bounces off a wall or the ground; cosmetic. Initial values, to tune by eye.

	/** How many marks there can be before a new one replaces the oldest. 0 leaves none. */
	UPROPERTY(Config, EditAnywhere, Category = "Bullet Marks", meta = (ClampMin = "0"))
	int32 MaxBulletMarks = 200;

	/** Width of a whole mark, chipped edge included. The hole itself is about a quarter of it. */
	UPROPERTY(Config, EditAnywhere, Category = "Bullet Marks", meta = (ClampMin = "0.1", Units = "cm"))
	float BulletMarkSizeCm = 20.f;

	// ---- Blood ----
	// Sprays from anyone who takes damage; cosmetic. Initial values, to tune by eye.

	/** Drops that fly from each hit. About a third leave stains where they land. 0 turns blood off. */
	UPROPERTY(Config, EditAnywhere, Category = "Blood", meta = (ClampMin = "0"))
	int32 BloodDrops = 30;

	/** How many stains there can be before a new one replaces the oldest. 0 leaves none. */
	UPROPERTY(Config, EditAnywhere, Category = "Blood", meta = (ClampMin = "0"))
	int32 MaxBloodStains = 200;

	/** Typical width of a whole stain, specks around it included. */
	UPROPERTY(Config, EditAnywhere, Category = "Blood", meta = (ClampMin = "0.1", Units = "cm"))
	float BloodStainSizeCm = 28.f;

	// ---- Death camera ----
	// What a dead player sees until they respawn: a fixed angle on their corpse. Initial values, to tune by eye.

	/** How far the view pulls back from the body. */
	UPROPERTY(Config, EditAnywhere, Category = "Death Camera", meta = (ClampMin = "0", Units = "cm"))
	float DeathCameraDistance = 350.f;

	/** How steeply it looks down on the body. */
	UPROPERTY(Config, EditAnywhere, Category = "Death Camera", meta = (ClampMin = "0", ClampMax = "85", Units = "deg"))
	float DeathCameraPitch = 25.f;

	/** Time to pull back out of the eyes. */
	UPROPERTY(Config, EditAnywhere, Category = "Death Camera", meta = (ClampMin = "0", Units = "s"))
	float DeathCameraPullBackSeconds = 0.6f;

	/** After a duel's last kill, cut from the corpse to the killer. During play that would give their position away. */
	UPROPERTY(Config, EditAnywhere, Category = "Death Camera")
	bool bDeathCameraShowsKillerAtMatchEnd = true;

	/** Time on the corpse before cutting to the killer. */
	UPROPERTY(Config, EditAnywhere, Category = "Death Camera", meta = (ClampMin = "0", Units = "s"))
	float DeathCameraKillerDelaySeconds = 1.5f;

	// ---- Duel ----
	// Initial values, to tune by play; the design doc doesn't set match rules yet.

	/** Kills to win a duel. */
	UPROPERTY(Config, EditAnywhere, Category = "Duel", meta = (ClampMin = "1"))
	int32 DuelKillsToWin = 5;

	/** Before a match both players are at their own ends and can move, but not fire. */
	UPROPERTY(Config, EditAnywhere, Category = "Duel", meta = (ClampMin = "0", Units = "s"))
	float DuelCountdownSeconds = 3.f;

	/** How long the result shows before a new match starts. */
	UPROPERTY(Config, EditAnywhere, Category = "Duel", meta = (ClampMin = "0", Units = "s"))
	float DuelMatchOverSeconds = 8.f;

	// ---- Bots ----
	// Initial values, to tune by play.

	/** The most bots a mode without a player limit takes. */
	UPROPERTY(Config, EditAnywhere, Category = "Bots", meta = (ClampMin = "0", ClampMax = "32"))
	int32 MaxBots = 8;

	UPROPERTY(Config, EditAnywhere, Category = "Bots")
	FBotSkill EasyBot;

	UPROPERTY(Config, EditAnywhere, Category = "Bots")
	FBotSkill NormalBot;

	UPROPERTY(Config, EditAnywhere, Category = "Bots")
	FBotSkill HardBot;

	/** What bots are called, in turn. */
	UPROPERTY(Config, EditAnywhere, Category = "Bots")
	TArray<FString> BotNames;

	/** Where a level has fewer player starts than players, bots start on open ground at least this far from anyone. */
	UPROPERTY(Config, EditAnywhere, Category = "Bots", meta = (ClampMin = "0", Units = "m"))
	float BotSpawnMinMetres = 40.f;

	/** And at most this far from a player start. */
	UPROPERTY(Config, EditAnywhere, Category = "Bots", meta = (ClampMin = "0", Units = "m"))
	float BotSpawnMaxMetres = 120.f;

	// ---- Motion tracker ----
	// The HUD's radar. Everyone has one, so moving fast near an opponent gives you away. Initial values, to tune by play.

	/** How far it reaches. */
	UPROPERTY(Config, EditAnywhere, Category = "Motion Tracker", meta = (ClampMin = "1", Units = "m"))
	float MotionTrackerRangeMetres = 25.f;

	/** Anyone slower than this doesn't show. The default is above crouching speed (300) and below walking speed (600). */
	UPROPERTY(Config, EditAnywhere, Category = "Motion Tracker", meta = (ClampMin = "0", Units = "cm/s"))
	float MotionTrackerMinSpeed = 320.f;

	/** How long a dot takes to fade, where it last moved, after its target slows down. */
	UPROPERTY(Config, EditAnywhere, Category = "Motion Tracker", meta = (ClampMin = "0", Units = "s"))
	float MotionTrackerFadeSeconds = 0.5f;

	// ---- Menu and loading ----

	/** The main menu level. Must also be the project's Game Default Map, where the engine goes after a disconnect. */
	UPROPERTY(Config, EditAnywhere, Category = "Menu", meta = (AllowedClasses = "/Script/Engine.World"))
	FSoftObjectPath MainMenuMap;

	/** Levels the main menu offers, in order. Add new ones to MapsToCook in DefaultGame.ini too. */
	UPROPERTY(Config, EditAnywhere, Category = "Menu")
	TArray<FPlayableMap> Maps;

	/** The loading screen stays at least this long, so quick loads don't flash it. */
	UPROPERTY(Config, EditAnywhere, Category = "Menu", meta = (ClampMin = "0", Units = "s"))
	float LoadingScreenMinSeconds = 0.75f;

	UPROPERTY(Config, EditAnywhere, Category = "Menu", meta = (ClampMin = "0", Units = "s"))
	float LoadingScreenFadeSeconds = 0.25f;

	// ---- Penetration ----

	/** Fraction of damage lost each time the bullet passes through a player (0 = none). */
	UPROPERTY(Config, EditAnywhere, Category = "Penetration", meta = (ClampMin = "0", ClampMax = "1"))
	float PenetrationDamageLoss = 0.f;

	/** Maximum players a bullet can pass through; 0 means no limit. */
	UPROPERTY(Config, EditAnywhere, Category = "Penetration", meta = (ClampMin = "0"))
	int32 MaxPenetrations = 0;

	// ---- Ricochet ----

	/**
	 * A bullet bounces when it meets world geometry at or below this angle from the surface. Keep it tiny: a standing
	 * player's eye is ~1.6 m up, so on flat ground every shot landing past 1.6 m / tan(angle) bounces
	 * (15 deg = 6 m, 3 deg = 30 m, 1 deg = 90 m).
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Ricochet", meta = (ClampMin = "0", ClampMax = "90", Units = "deg"))
	float RicochetMaxAngleDegrees = 1.f;

	UPROPERTY(Config, EditAnywhere, Category = "Ricochet", meta = (ClampMin = "0"))
	int32 MaxRicochets = 1;

	/** Fraction of speed kept per bounce. */
	UPROPERTY(Config, EditAnywhere, Category = "Ricochet", meta = (ClampMin = "0", ClampMax = "1"))
	float RicochetSpeedKept = 0.6f;

	// ---- Networking ----

	/** Furthest back the server rewinds targets to match a shooter's view. */
	UPROPERTY(Config, EditAnywhere, Category = "Networking", meta = (ClampMin = "0", Units = "s"))
	float MaxRewindSeconds = 0.3f;

	/** How far (cm) a shot's claimed view origin may be from the server's view of the shooter. */
	UPROPERTY(Config, EditAnywhere, Category = "Networking", meta = (ClampMin = "0", Units = "cm"))
	float MaxViewOriginErrorCm = 200.f;

	/** Interpolation delay added to the rewind, to match how far behind clients render other players. */
	UPROPERTY(Config, EditAnywhere, Category = "Networking", meta = (ClampMin = "0", Units = "s"))
	float ClientInterpDelaySeconds = 0.f;

	// ---- Damage sections ----

	/** Damage sections of players and dummies, attached to the character skeleton. */
	UPROPERTY(Config, EditAnywhere, Category = "Damage Sections")
	TArray<FDamageSectionDef> DamageSections;

	// ---- Content (no logic, just which assets to show) ----

	/**
	 * The body of players and dummies. It must use the mannequin's skeleton and rest pose, which the animations and damage
	 * sections are made for. Modelled by scripts/blender/create_soldier.py and imported by scripts/editor/create_soldier.py.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.SkeletalMesh"))
	FSoftObjectPath CharacterMesh;

	/** Standing pose. */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.AnimationAsset"))
	FSoftObjectPath IdleAnimation;

	/** 2D blend space: X = movement direction (-180..180 deg), Y = speed (cm/s). */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.BlendSpace"))
	FSoftObjectPath MoveBlendSpace;

	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.AnimationAsset"))
	FSoftObjectPath FallAnimation;

	/** Crouched and standing still. */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.AnimationAsset"))
	FSoftObjectPath CrouchIdleAnimation;

	/** Crouched and moving: a 2D blend space of direction (-180..180) and speed, like MoveBlendSpace. */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.BlendSpace"))
	FSoftObjectPath CrouchMoveBlendSpace;

	/** Played once when crouching while standing still. */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.AnimationAsset"))
	FSoftObjectPath CrouchEnterAnimation;

	/** Played once when standing up while still. */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.AnimationAsset"))
	FSoftObjectPath CrouchExitAnimation;

	/**
	 * The rifle others hold, and the one dropped on death: forward is +X, up is +Z, the origin is the grip and the scale
	 * is real (cm). Its "Screen" material slot shows the thermal feed and its "Lens" slot is the scope's glass. Modelled
	 * by scripts/blender/create_rifle.py and imported by scripts/editor/create_rifle.py.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath RifleMesh;

	/** The same rifle in first person, in the pieces its reload moves, all with the rifle's origin: everything else, */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath RifleFrameMesh;

	/** the bolt with its handle, */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath RifleBoltMesh;

	/** and the magazine. */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath RifleMagazineMesh;

	/**
	 * The rifle's spent casing: 9.9 cm long at real scale, +Z toward the mouth, origin at the middle. Modelled by
	 * scripts/blender/create_casing.py and imported by scripts/editor/create_casing.py.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath CasingMesh;

	/**
	 * The sticky grenade, thrown or lying on the map: 12 cm across at real scale. Its "Core" material slot is the light
	 * inside. Modelled by scripts/blender/create_grenade.py and imported by scripts/editor/create_grenade.py.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath GrenadeMesh;

	/** What the grenade's wisps and explosion are drawn with. */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath GrenadeSmokeMaterial;

	/** The decal a bullet leaves on what it hits. Made by scripts/editor/create_bullet_mark_material.py. */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath BulletMarkMaterial;

	/** What drops of blood are drawn with. This and the next two are made by scripts/editor/create_blood_materials.py. */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath BloodDropMaterial;

	/** The puff of blood at a hit. */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath BloodMistMaterial;

	/** The decal a drop of blood leaves where it lands. */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath BloodStainMaterial;

	// ---- Scope screen ----
	// The rifle's thermal screen, seen by the player holding it: a small capture along the aim, shown on the rifle.

	/** Material on the rifle's Screen slot; its texture parameter "Feed" receives the capture. */
	UPROPERTY(Config, EditAnywhere, Category = "Scope Screen", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath ScopeScreenMaterial;

	/** Post-process material the capture renders through: turns the scene into the heat view. */
	UPROPERTY(Config, EditAnywhere, Category = "Scope Screen", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath ScopeThermalMaterial;

	/** Capture resolution in pixels. Low on purpose: it's a small, chunky display. */
	UPROPERTY(Config, EditAnywhere, Category = "Scope Screen")
	FIntPoint ScopeFeedResolution = FIntPoint(160, 100);

	/** Horizontal field of view of the capture (degrees). */
	UPROPERTY(Config, EditAnywhere, Category = "Scope Screen", meta = (ClampMin = "5", ClampMax = "120"))
	float ScopeFeedFieldOfView = 40.f;

	/** Captures per second. */
	UPROPERTY(Config, EditAnywhere, Category = "Scope Screen", meta = (ClampMin = "1", ClampMax = "60"))
	float ScopeFeedRate = 15.f;

	/** How far the capture sees (cm); 0 is unlimited. */
	UPROPERTY(Config, EditAnywhere, Category = "Scope Screen", meta = (ClampMin = "0"))
	float ScopeFeedRange = 30000.f;

	// ---- Scope glass ----
	// The scope's lens mirrors what's behind the player holding the rifle, from a small capture looking back.

	/** Width and height of the reflection in pixels. */
	UPROPERTY(Config, EditAnywhere, Category = "Scope Glass", meta = (ClampMin = "16", ClampMax = "1024"))
	int32 LensReflectionResolution = 256;

	/** Field of view of the reflection (degrees). Wide, since the glass is curved. */
	UPROPERTY(Config, EditAnywhere, Category = "Scope Glass", meta = (ClampMin = "60", ClampMax = "150"))
	float LensReflectionFieldOfView = 130.f;

	/** Reflection updates per second; 0 turns the capture off and leaves plain glass. */
	UPROPERTY(Config, EditAnywhere, Category = "Scope Glass", meta = (ClampMin = "0", ClampMax = "120"))
	float LensReflectionRate = 30.f;

	// ---- Shot trail ----
	// One ribbon of smoke along the bullet's path. It holds as a solid line, then bends out of shape and fades at the
	// same time, like a contrail in the wind. Tuned by eye.

	/** Distance between the ribbon's points. Keep it well under the warp wavelength, or bends turn into corners. */
	UPROPERTY(Config, EditAnywhere, Category = "Shot Trail", meta = (ClampMin = "5", Units = "cm"))
	float TrailSpacingCm = 25.f;

	/** Width of a fresh trail. */
	UPROPERTY(Config, EditAnywhere, Category = "Shot Trail", meta = (ClampMin = "0.1", Units = "cm"))
	float TrailWidthCm = 5.f;

	/** Time the trail stays solid and straight. */
	UPROPERTY(Config, EditAnywhere, Category = "Shot Trail", meta = (ClampMin = "0", Units = "s"))
	float TrailHoldSeconds = 0.5f;

	/** Time it then takes to bend and fade away, both at once. */
	UPROPERTY(Config, EditAnywhere, Category = "Shot Trail", meta = (ClampMin = "0.05", Units = "s"))
	float TrailFadeSeconds = 2.f;

	/** Patches of the trail fade up to this fraction sooner. 0 fades it evenly. */
	UPROPERTY(Config, EditAnywhere, Category = "Shot Trail", meta = (ClampMin = "0", ClampMax = "0.95"))
	float TrailFadeVariation = 0.35f;

	/** Roughly how far the smoke drifts off the line by the end. 0 keeps it straight. */
	UPROPERTY(Config, EditAnywhere, Category = "Shot Trail", meta = (ClampMin = "0", Units = "cm"))
	float TrailWarpCm = 80.f;

	/** Length of the bends along the trail. Shorter looks more zigzag. */
	UPROPERTY(Config, EditAnywhere, Category = "Shot Trail", meta = (ClampMin = "50", Units = "cm"))
	float TrailWarpWavelengthCm = 500.f;

	/** How many times wider the trail is by the end of the fade. */
	UPROPERTY(Config, EditAnywhere, Category = "Shot Trail", meta = (ClampMin = "1"))
	float TrailSpread = 2.5f;

	/** Opacity of a fresh trail. */
	UPROPERTY(Config, EditAnywhere, Category = "Shot Trail", meta = (ClampMin = "0", ClampMax = "1"))
	float TrailOpacity = 0.6f;

	/** The trail gets softer edges past this distance, and again each time it doubles. Zooming in counts as closer. */
	UPROPERTY(Config, EditAnywhere, Category = "Shot Trail", meta = (ClampMin = "0", Units = "cm"))
	float TrailLodDistanceCm = 1500.f;

	/** The far end never gets thinner on screen than this. */
	UPROPERTY(Config, EditAnywhere, Category = "Shot Trail", meta = (ClampMin = "0"))
	float TrailMinWidthPixels = 2.f;

	// ---- Audio ----
	// Cues the world hears play at their location, with each sound's own attenuation. The shooter's own rifle
	// sounds and the victim's shield cues play 2D. Placeholders come from scripts/editor/create_placeholder_audio.py.

	/** The rifle's reports, cycled through shot by shot. Loud and far-carrying, so others can tell where a shot came from. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	TArray<FSoftObjectPath> FireSounds;

	/** The bolt cycling, CycleDelaySeconds after a shot (shooter only). */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath CycleSound;

	/** The trigger pulled on an empty magazine (shooter only). */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath DryFireSound;

	/** A spent casing hitting the ground, louder the harder it lands. Heard only close by. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath CasingBounceSound;

	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath ZoomInSound;

	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath ZoomOutSound;

	/** Others hear it too, from the rifle. How far it carries is set by the sound's attenuation. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath ReloadSound;

	/** A bullet passing close to you: you were shot at, even if it missed. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath NearMissSound;

	/** How close another player's bullet has to pass your head for the near-miss crack. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (ClampMin = "0", Units = "cm"))
	float NearMissRadiusCm = 250.f;

	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath WorldImpactSound;

	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath RicochetSound;

	/** A hit absorbed by the shield. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath ShieldHitSound;

	/** A hit that takes the shield down. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath ShieldBreakSound;

	/** A hit on a target with no shield left. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath BodyHitSound;

	/** A headshot kill. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath HeadshotSound;

	/** A ragdoll hitting the ground: one at random for each body part that lands, louder the harder it does. Single knocks, as a fall plays several. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	TArray<FSoftObjectPath> BodyThudSounds;

	/** Footsteps, cycled through step by step. How far they carry is set by the sounds' attenuation. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	TArray<FSoftObjectPath> FootstepSounds;

	/** Your own footsteps, next to how loud others' are up close. Barely there: it's others you need to hear. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (ClampMin = "0"))
	float FootstepOwnVolume = 0.02f;

	/** Crouched footsteps, next to running ones. 0 makes them silent. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (ClampMin = "0"))
	float FootstepCrouchVolume = 0.3f;

	/** Throwing a grenade. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath GrenadeThrowSound;

	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath GrenadeBounceSound;

	/** A grenade sticking to someone. They and the thrower hear it 2D. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath GrenadeStickSound;

	/** The fuse burning; follows the grenade. Made to last GrenadeFuseSeconds. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath GrenadeFuseSound;

	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath GrenadeExplosionSound;

	/** Taking a grenade off the ground (taker only). */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath GrenadePickupSound;

	/** The rifle swung in a melee attack. The attacker hears theirs 2D. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath MeleeSwingSound;

	/** Its stock landing on someone, along with what the hit did to their shield or body. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath MeleeHitSound;

	/** The shooter also hears their hits, 2D at this volume, however far away the target is. 0 turns it off. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (ClampMin = "0"))
	float ShooterHitSoundVolume = 0.6f;

	/** Repeats for the victim while their shield is low. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath LowShieldWarningSound;

	/** Shield fraction below which the warning repeats. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (ClampMin = "0", ClampMax = "1"))
	float LowShieldWarningFraction = 0.25f;

	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (ClampMin = "0.05", Units = "s"))
	float LowShieldWarningInterval = 0.45f;

	/** Plays for the victim when their shield starts recharging. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath ShieldRechargeSound;

	// ---- Debug ----

	/** How long the shot debug view (ss.Debug.Shots) keeps each shot on screen. */
	UPROPERTY(Config, EditAnywhere, Category = "Debug", meta = (ClampMin = "0", Units = "s"))
	float DebugDrawSeconds = 6.f;

	// ---- Derived values ----

	const FBotSkill& GetBotSkill(EBotDifficulty Difficulty) const
	{
		return Difficulty == EBotDifficulty::Easy ? EasyBot : Difficulty == EBotDifficulty::Hard ? HardBot : NormalBot;
	}

	float WuToCm(float Wu) const { return Wu * CmPerWorldUnit; }
	float CmToWu(float Cm) const { return Cm / CmPerWorldUnit; }
	float SimTickSeconds() const { return 1.f / FMath::Max(SimTickRateHz, 1.f); }
	float HitscanRangeCm() const { return WuToCm(HitscanRangeWU); }
	float ProjectileSpeedCm() const { return WuToCm(ProjectileSpeedWU); }
	float MaxRangeCm() const { return WuToCm(MaxRangeWU); }
	int32 FireIntervalTicks() const { return FMath::Max(1, FMath::CeilToInt(FireIntervalSeconds * SimTickRateHz - KINDA_SMALL_NUMBER)); }
};

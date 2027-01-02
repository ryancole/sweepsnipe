// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Misc/EnumRange.h"
#include "UObject/SoftObjectPtr.h"
#include "SweepSnipeSettings.generated.h"

/** What the announcer has a line for, from the least special to the most: of several at once, the last here is the one to hear. Replays hold the numbers. */
UENUM()
enum class EAnnouncement : uint8
{
	Headshot = 1,
	RocketKill,
	LongShot,
	/** A rifle kill without looking through the scope. */
	NoScope,
	Backstab,
	/** Killed by the grenade stuck to them. */
	StuckKill,
	/** Several kills without dying. */
	Streak,
	/** The game mode, as a match begins. This and the next are for everyone in it. */
	Duel,
	/** Someone needs only one more kill. */
	MatchPoint,
};
ENUM_RANGE_BY_FIRST_AND_LAST(EAnnouncement, EAnnouncement::Headshot, EAnnouncement::MatchPoint);

/** Different ways to say the same thing. */
USTRUCT()
struct FAnnouncerLines
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Announcer", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	TArray<FSoftObjectPath> Sounds;
};

/** Which kind of damage section a capsule is. Damage depends only on this. */
/** What the map is made of at a place: see Effects/Surface.h. The numbers are the engine's physical surfaces in DefaultEngine.ini. */
UENUM()
enum class ESurface : uint8
{
	/** Concrete, brick, plaster and rock, and whatever doesn't say. */
	Stone = 1,
	Metal = 2,
	Wood = 3,
	/** Soil and grass. */
	Earth = 4,
};

/** What's seen and heard of a bullet that hits a surface. */
USTRUCT()
struct FSurfaceImpact
{
	GENERATED_BODY()

	/** Sparks, dust and so on. Made by scripts/create-effects.ps1. */
	UPROPERTY(Config, EditAnywhere, Category = "Surface", meta = (AllowedClasses = "/Script/Niagara.NiagaraSystem"))
	FSoftObjectPath Effect;

	/** Cycled through hit by hit. */
	UPROPERTY(Config, EditAnywhere, Category = "Surface", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	TArray<FSoftObjectPath> Sounds;

	/** The decal it leaves. Made by scripts/editor/create_bullet_mark_materials.py. */
	UPROPERTY(Config, EditAnywhere, Category = "Surface", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath Mark;

	/** How large that is, next to BulletMarkSizeCm. */
	UPROPERTY(Config, EditAnywhere, Category = "Surface", meta = (ClampMin = "0.1"))
	float MarkScale = 1.f;
};

/** A footstep on a surface. */
USTRUCT()
struct FSurfaceFootsteps
{
	GENERATED_BODY()

	/** Cycled through step by step. One is enough if it's a MetaSound that varies by itself. */
	UPROPERTY(Config, EditAnywhere, Category = "Surface", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	TArray<FSoftObjectPath> Sounds;
};

/** What a team's players wear, over the soldier's materials (scripts/editor/create_soldier.py). */
USTRUCT()
struct FTeamColors
{
	GENERATED_BODY()

	/** The armor, most of what one sees. */
	UPROPERTY(EditAnywhere, Category = "Team")
	FLinearColor Plates = FLinearColor::White;

	/** The crest, and what's painted on the armor. */
	UPROPERTY(EditAnywhere, Category = "Team")
	FLinearColor Markings = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Team")
	FLinearColor Suit = FLinearColor::Black;

	UPROPERTY(EditAnywhere, Category = "Team")
	FLinearColor Lights = FLinearColor::White;
};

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

/** Something heard from places in a map: all the time from each of them, or now and then from one of them. */
USTRUCT(BlueprintType)
struct FAmbientSource
{
	GENERATED_BODY()

	/** One at random each time. If it's heard all the time, only the first, which has to loop. */
	UPROPERTY(EditAnywhere, Category = "Ambience", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	TArray<FSoftObjectPath> Sounds;

	UPROPERTY(EditAnywhere, Category = "Ambience")
	TArray<FVector> Places;

	UPROPERTY(EditAnywhere, Category = "Ambience", meta = (ClampMin = "0"))
	float Volume = 1.f;

	/** The shortest and longest wait between one and the next, wherever it is. 0 for a sound that never stops. */
	UPROPERTY(EditAnywhere, Category = "Ambience", meta = (ClampMin = "0", Units = "s"))
	float MinWaitSeconds = 0.f;

	UPROPERTY(EditAnywhere, Category = "Ambience", meta = (ClampMin = "0", Units = "s"))
	float MaxWaitSeconds = 0.f;

	bool IsLoop() const { return MaxWaitSeconds <= 0.f; }
};

/** An effect that a map has all the time. */
USTRUCT()
struct FMapEffect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Effect", meta = (AllowedClasses = "/Script/Niagara.NiagaraSystem"))
	FSoftObjectPath Effect;

	/** World space (cm). */
	UPROPERTY(EditAnywhere, Category = "Effect")
	TArray<FVector> Places;
};

/** What a map does to the sounds in it. Measure a change against footsteps: see etc/design/ambience.md. */
USTRUCT()
struct FMapReverb
{
	GENERATED_BODY()

	/** How long it rings on. The engine's own scale, not seconds: 0.3 gives about 1.6 s, 1 gives 2.3 and 3.5 gives 3.5. */
	UPROPERTY(EditAnywhere, Category = "Reverb", meta = (ClampMin = "0.1", ClampMax = "20"))
	float Decay = 1.f;

	/** Until the first echo: how far off the walls are. */
	UPROPERTY(EditAnywhere, Category = "Reverb", meta = (ClampMin = "0", ClampMax = "0.3", Units = "s"))
	float EchoSeconds = 0.05f;

	UPROPERTY(EditAnywhere, Category = "Reverb", meta = (ClampMin = "0", ClampMax = "3.16"))
	float EchoGain = 0.f;

	/** Of everything after the first echoes. 0 is none. */
	UPROPERTY(EditAnywhere, Category = "Reverb", meta = (ClampMin = "0", ClampMax = "1"))
	float Gain = 0.f;

	/** How much of the treble comes back: less from grass and far walls. */
	UPROPERTY(EditAnywhere, Category = "Reverb", meta = (ClampMin = "0.1", ClampMax = "1"))
	float Treble = 0.5f;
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

	/** The view behind the lobby. Its panel covers the left, so what's worth seeing goes right of the middle. */
	UPROPERTY(EditAnywhere, Category = "Map")
	FVector LobbyViewLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Map")
	FRotator LobbyViewRotation = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, Category = "Map", meta = (ClampMin = "10", ClampMax = "150", Units = "deg"))
	float LobbyViewFOV = 75.f;

	/** Heard everywhere in the map, all the time (UAmbienceSubsystem). */
	UPROPERTY(EditAnywhere, Category = "Map", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath AmbienceBed;

	UPROPERTY(EditAnywhere, Category = "Map")
	TArray<FAmbientSource> Ambience;

	/** UParticleEffectsSubsystem. */
	UPROPERTY(EditAnywhere, Category = "Map")
	TArray<FMapEffect> Effects;

	/** UReverbSubsystem. */
	UPROPERTY(EditAnywhere, Category = "Map")
	FMapReverb Reverb;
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

	/** The one with this package or object path, or null. */
	const FPlayableMap* FindMap(const FString& Path) const;

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	// ---- Simulation ----

	/** Weapon simulation rate. One tick is the sweep window. */
	UPROPERTY(Config, EditAnywhere, Category = "Simulation", meta = (ClampMin = "1", ClampMax = "240", Units = "Hz"))
	float SimTickRateHz = 30.f;

	/** Centimetres per Halo world unit. 304.8 cm means 1 wu = 10 ft. */
	UPROPERTY(Config, EditAnywhere, Category = "Simulation", meta = (ClampMin = "0.01", Units = "cm"))
	float CmPerWorldUnit = 304.8f;

	// ---- Movement ----

	/** How fast a player on the ground gets up to speed, stops and turns round (wu/s^2). Lower is heavier. See etc/design/movement.md. */
	UPROPERTY(Config, EditAnywhere, Category = "Movement", meta = (ClampMin = "0.1"))
	float GroundAccelerationWU = 9.6f;

	/** The same while crouched and no faster than one crouches (wu/s^2). */
	UPROPERTY(Config, EditAnywhere, Category = "Movement", meta = (ClampMin = "0.1"))
	float CrouchedAccelerationWU = 4.8f;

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

	/** No firing or zooming for this long. The first-person reload animation stretches to fit; its sound is made for 2.5 s. */
	UPROPERTY(Config, EditAnywhere, Category = "Rifle|Handling", meta = (ClampMin = "0", Units = "s"))
	float ReloadSeconds = 2.5f;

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

	// ---- Changing weapons ----

	/** Hands busy from pressing the key: the old gun goes down, then the new one comes up. */
	UPROPERTY(Config, EditAnywhere, Category = "Weapons", meta = (ClampMin = "0.01", Units = "s"))
	float WeaponSwitchSeconds = 0.6f;

	// ---- Rocket launcher ----
	// A power weapon picked up on the map. Fire interval, speeds, range, damage and zoom are the Halo 3 figures in the brief
	// (second-hand, not checked); the rest are initial values, to tune by play.

	/** Rockets in the launcher: one in the breech and one on the tray. It shows no more than two. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Handling", meta = (ClampMin = "1"))
	int32 LauncherMagazineSize = 2;

	/** The most rockets carried besides those in the launcher. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Handling", meta = (ClampMin = "0"))
	int32 LauncherMaxReserve = 6;

	/** In a launcher found on the map, those loaded included. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Handling", meta = (ClampMin = "1"))
	int32 LauncherPickupRockets = 4;

	/** 1.25 shots a second. The second rocket feeds in this time. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Handling", meta = (ClampMin = "0", Units = "s"))
	float LauncherFireIntervalSeconds = 0.8f;

	/** No firing or zooming for this long. The animation stretches to fit; its sound is made for 3.5 s. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Handling", meta = (ClampMin = "0", Units = "s"))
	float LauncherReloadSeconds = 3.5f;

	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Handling")
	TArray<float> LauncherZoomLevels;

	/** Pitch kick applied to the view after each shot. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Handling", meta = (Units = "deg"))
	float LauncherRecoilDegrees = 1.5f;

	/** Before a launcher taken from the map comes back. It also does for a duel's next match. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Handling", meta = (ClampMin = "0", Units = "s"))
	float LauncherRespawnSeconds = 120.f;

	/** How long one dropped by a dead player stays. 0 drops none. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Handling", meta = (ClampMin = "0", Units = "s"))
	float LauncherDroppedSeconds = 30.f;

	/** Speed as it leaves, in wu per second: 7 wu is 21 m. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Rocket", meta = (ClampMin = "0.1"))
	float RocketStartSpeedWU = 7.f;

	/** Speed it works up to: 16 wu is 49 m. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Rocket", meta = (ClampMin = "0.1"))
	float RocketTopSpeedWU = 16.f;

	/** Speed gained per second. The default gets there in 1 s, 35 m out. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Rocket", meta = (ClampMin = "0"))
	float RocketAccelerationWU = 9.f;

	/** It explodes after going this far. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Rocket", meta = (ClampMin = "1"))
	float RocketMaxRangeWU = 175.f;

	/** Downward acceleration in flight (cm/s^2): a tenth of the world's, so it drops 3 m over the first 100. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Rocket", meta = (ClampMin = "0"))
	float RocketGravity = 98.f;

	/** Its size when it meets the world or a player. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Rocket", meta = (ClampMin = "0.5", Units = "cm"))
	float RocketRadiusCm = 5.f;

	/** Its size to a bullet, which sets it off. More generous, since it's a small, moving target. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Rocket", meta = (ClampMin = "0", Units = "cm"))
	float RocketHitRadiusCm = 15.f;

	/** Speed that another explosion right beside a rocket knocks it away with. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Rocket", meta = (ClampMin = "0", Units = "cm/s"))
	float RocketKnockSpeed = 2500.f;

	/** The explosion's edge: 1.7 wu is 5.2 m. With the damage below it kills a full player within 4 m. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Explosion", meta = (ClampMin = "0"))
	float RocketBlastRadiusWU = 1.7f;

	/** Damage in the middle, falling linearly... */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Explosion", meta = (ClampMin = "0"))
	float RocketMaxDamage = 240.f;

	/** ...to this at the edge. Beyond it there's none. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Explosion", meta = (ClampMin = "0"))
	float RocketEdgeDamage = 80.f;

	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Explosion")
	FLinearColor RocketExplosionColor = FLinearColor(1.f, 0.3f, 0.05f);

	/** How long the explosion's smoke takes to clear. Shorter than a grenade's: it isn't cover. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Explosion", meta = (ClampMin = "0.1", Units = "s"))
	float RocketSmokeSeconds = 1.f;

	/** How long the trail behind a rocket hangs in the air. */
	UPROPERTY(Config, EditAnywhere, Category = "Rocket Launcher|Rocket", meta = (ClampMin = "0.1", Units = "s"))
	float RocketTrailSeconds = 1.6f;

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

	// ---- Knocking things about ----
	// Pickups on the ground and thrown grenades are pushed by shots, explosions and melee, by how heavy they are. Initial
	// values, to tune by feel. Impulses are kg cm/s: divided by the mass, they're the speed given.

	UPROPERTY(Config, EditAnywhere, Category = "Knocking", meta = (ClampMin = "0.1", Units = "kg"))
	float GrenadeMassKg = 1.5f;

	UPROPERTY(Config, EditAnywhere, Category = "Knocking", meta = (ClampMin = "0.1", Units = "kg"))
	float LauncherMassKg = 14.f;

	/** A bullet passing through. Moves a launcher at 2.5 m/s. */
	UPROPERTY(Config, EditAnywhere, Category = "Knocking", meta = (ClampMin = "0"))
	float ShotImpulse = 3500.f;

	/** A melee blow that hits nobody. */
	UPROPERTY(Config, EditAnywhere, Category = "Knocking", meta = (ClampMin = "0"))
	float MeleeImpulse = 4500.f;

	/** In the middle of a grenade's explosion, falling evenly to nothing at its damage radius. */
	UPROPERTY(Config, EditAnywhere, Category = "Knocking", meta = (ClampMin = "0"))
	float GrenadeBlastImpulse = 12000.f;

	/** The same for a rocket's, whose radius is smaller. */
	UPROPERTY(Config, EditAnywhere, Category = "Knocking", meta = (ClampMin = "0"))
	float RocketBlastImpulse = 16000.f;

	/** The most speed one knock gives, or light things would leave the map. */
	UPROPERTY(Config, EditAnywhere, Category = "Knocking", meta = (ClampMin = "0", Units = "cm/s"))
	float KnockMaxSpeed = 1000.f;

	/** How far from the eye a melee reaches something on the ground. Further than it reaches people, or it wouldn't get down there. */
	UPROPERTY(Config, EditAnywhere, Category = "Knocking", meta = (ClampMin = "0", Units = "cm"))
	float MeleeItemReachCm = 240.f;

	/** A pickup that was knocked from its place, and that nobody took or knocked again, goes back after this long. */
	UPROPERTY(Config, EditAnywhere, Category = "Knocking", meta = (ClampMin = "0", Units = "s"))
	float PickupReturnSeconds = 30.f;

	// ---- Input ----

	/** Degrees of view rotation per mouse count, which the player's own sensitivity multiplies (UPlayerSettings). No cap: one tick bounds how far a sweep reaches. */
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

	// ---- Corpses ----
	// The ragdoll left by a dead player or dummy; cosmetic. Initial values, to tune by eye.

	/** How long a corpse stays, including after its player has respawned. 0 leaves none. */
	UPROPERTY(Config, EditAnywhere, Category = "Corpses", meta = (ClampMin = "0", Units = "s"))
	float CorpseSeconds = 10.f;

	/** Speed a killing bullet gives the part of the body it hits. The rest only gets what the joints pass on. */
	UPROPERTY(Config, EditAnywhere, Category = "Corpses", meta = (ClampMin = "0", Units = "cm/s"))
	float CorpseBulletSpeed = 900.f;

	/** Speed a killing explosion or melee attack adds to the whole body, away from it. */
	UPROPERTY(Config, EditAnywhere, Category = "Corpses", meta = (ClampMin = "0", Units = "cm/s"))
	float CorpsePushSpeed = 350.f;

	/** Upward speed that adds as well, so the body leaves the ground instead of friction stopping it at once. */
	UPROPERTY(Config, EditAnywhere, Category = "Corpses", meta = (ClampMin = "0", Units = "cm/s"))
	float CorpseLiftSpeed = 180.f;

	/** Extra speed for the part of the body nearest to it. Also how fast explosions throw those already dead. */
	UPROPERTY(Config, EditAnywhere, Category = "Corpses", meta = (ClampMin = "0", Units = "cm/s"))
	float CorpseHitSpeed = 600.f;

	/** Speed a later bullet gives the body part, or the dropped rifle, that it passes through. The rest of the body gets less. */
	UPROPERTY(Config, EditAnywhere, Category = "Corpses", meta = (ClampMin = "0", Units = "cm/s"))
	float CorpseShotSpeed = 500.f;

	/** How long the muscles take to let go, so that the body folds round the hit instead of going limp at once. Shorter after a headshot. 0 for limp at once. */
	UPROPERTY(Config, EditAnywhere, Category = "Corpses", meta = (ClampMin = "0", Units = "s"))
	float CorpseTensionSeconds = 1.f;

	/** How hard they pull at first: how many times a second a joint would swing to where they want it. */
	UPROPERTY(Config, EditAnywhere, Category = "Corpses", meta = (ClampMin = "0"))
	float CorpseTension = 6.f;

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

	/** Width of a whole mark on stone, chipped edge included. The hole itself is about a quarter of it. */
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
	// What a dead player sees until they respawn: their corpse, which they can look around. Initial values, to tune by eye.

	/** How far the view pulls back from the body. */
	UPROPERTY(Config, EditAnywhere, Category = "Death Camera", meta = (ClampMin = "0", Units = "cm"))
	float DeathCameraDistance = 350.f;

	/** How steeply it looks down on the body, until the player turns it. */
	UPROPERTY(Config, EditAnywhere, Category = "Death Camera", meta = (ClampMin = "0", ClampMax = "85", Units = "deg"))
	float DeathCameraPitch = 25.f;

	/** Time to pull back out of the eyes. */
	UPROPERTY(Config, EditAnywhere, Category = "Death Camera", meta = (ClampMin = "0", Units = "s"))
	float DeathCameraPullBackSeconds = 0.6f;

	// ---- Menu and loading ----

	/** The main menu level. Must also be the project's Game Default Map, where the engine goes after a disconnect. */
	UPROPERTY(Config, EditAnywhere, Category = "Menu", meta = (AllowedClasses = "/Script/Engine.World"))
	FSoftObjectPath MainMenuMap;

	/** Levels the main menu offers, in order. Add new ones to MapsToCook in DefaultGame.ini too. */
	UPROPERTY(Config, EditAnywhere, Category = "Menu")
	TArray<FPlayableMap> Maps;

	/** Where packaged games ask for dedicated servers: src/MatchService, on Azure. -MatchService=<url> on the command line overrides it. */
	UPROPERTY(Config, EditAnywhere, Category = "Menu")
	FString MatchServiceUrl;

	/** The same for the project run through the editor's binary: a service on this machine. */
	UPROPERTY(Config, EditAnywhere, Category = "Menu")
	FString EditorMatchServiceUrl = TEXT("http://127.0.0.1:8080");

	/** The loading screen stays at least this long, so quick loads don't flash it. */
	UPROPERTY(Config, EditAnywhere, Category = "Menu", meta = (ClampMin = "0", Units = "s"))
	float LoadingScreenMinSeconds = 0.75f;

	UPROPERTY(Config, EditAnywhere, Category = "Menu", meta = (ClampMin = "0", Units = "s"))
	float LoadingScreenFadeSeconds = 0.25f;

	/** How much longer the loading screen may stay for shaders to compile. Mostly the first time a level is played, or after a driver update. 0 doesn't wait. */
	UPROPERTY(Config, EditAnywhere, Category = "Menu", meta = (ClampMin = "0", Units = "s"))
	float LoadingScreenMaxShaderSeconds = 20.f;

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

	/**
	 * Red's and Blue's, in that order. Whoever has no team, like the dummies, keeps the mesh's own colors. Keep the plates
	 * about equally bright, or one team is easier to see than the other.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Content")
	TArray<FTeamColors> TeamColors;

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

	/** The same rifle in the pieces its reload moves, all with the rifle's origin: everything else, */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath RifleFrameMesh;

	/** that in first person, with a longer stock that runs out of the view, */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath RifleViewFrameMesh;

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

	/**
	 * The rocket launcher, dropped or lying on the map: forward is +X, up is +Z, the origin is the grip and the scale is real
	 * (cm). Modelled by scripts/blender/create_launcher.py and imported by scripts/editor/create_launcher.py.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath LauncherMesh;

	/** The same launcher in someone's hands, in the pieces that move, all with the launcher's origin: everything else, */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath LauncherFrameMesh;

	/** the sleeve round its breech, */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath LauncherSleeveMesh;

	/** the tray above it, */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath LauncherTrayMesh;

	/** and a rocket on the tray, its fins folded. */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath LauncherRocketMesh;

	/** A rocket in flight: forward is +X, the origin is its middle. */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath RocketMesh;

	/** What the smoke and explosions of grenades and rockets are drawn with. */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath GrenadeSmokeMaterial;

	/** A bullet hitting the map. One that bounces off has the same effect, but its own sound. A surface that isn't here is as stone. */
	UPROPERTY(Config, EditAnywhere, Category = "Content")
	TMap<ESurface, FSurfaceImpact> BulletImpacts;

	/** A shield that's hit and holds. This and the next two are made by scripts/create-effects.ps1. */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Niagara.NiagaraSystem"))
	FSoftObjectPath ShieldHitEffect;

	/** A shield that breaks. */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Niagara.NiagaraSystem"))
	FSoftObjectPath ShieldBreakEffect;

	/** A vent throwing someone. */
	UPROPERTY(Config, EditAnywhere, Category = "Content", meta = (AllowedClasses = "/Script/Niagara.NiagaraSystem"))
	FSoftObjectPath VentSprayEffect;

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

	/** The smoke thins and narrows to nothing over this length: behind the bullet as it flies, and where the trail starts. */
	UPROPERTY(Config, EditAnywhere, Category = "Shot Trail", meta = (ClampMin = "0", Units = "cm"))
	float TrailTipCm = 70.f;

	UPROPERTY(Config, EditAnywhere, Category = "Shot Trail", meta = (ClampMin = "0", Units = "cm"))
	float TrailStartCm = 50.f;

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

	/** The bolt cycling, CycleDelaySeconds after a shot (shooter only). Cycled through shot by shot too. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	TArray<FSoftObjectPath> CycleSounds;

	/** The trigger pulled with no rounds left, in the magazine or in reserve (shooter only). */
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
	FSoftObjectPath RicochetSound;

	/** A hit absorbed by the shield, cycled through hit by hit. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	TArray<FSoftObjectPath> ShieldHitSounds;

	/** A hit that takes the shield down. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath ShieldBreakSound;

	/** A hit on a target with no shield left. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath BodyHitSound;

	/** A headshot kill. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath HeadshotSound;

	/** The cry of someone killed, from their body: one after another. Mono, as it comes from somewhere. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	TArray<FSoftObjectPath> DeathCrySounds;

	/** The scream of someone who fell off the map instead, going down with them. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	TArray<FSoftObjectPath> FallScreamSounds;

	/** A ragdoll hitting the ground: one at random for each body part that lands, louder the harder it does. Single knocks, as a fall plays several. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	TArray<FSoftObjectPath> BodyThudSounds;

	/** Footsteps, by what's underfoot. None may be easier to hear than another. How far they carry is set by the sounds' attenuation. A surface that isn't here is as stone. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio")
	TMap<ESurface, FSurfaceFootsteps> Footsteps;

	/** A surge vent throwing someone. It carries across the map. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath VentSound;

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

	/** One gun put away and the other brought up. Others hear it close by. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath WeaponSwitchSound;

	/** A rocket leaving. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath LauncherFireSound;

	/** A rocket pushed onto the tray in a reload. Others hear it too, as they do the rifle's. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath LauncherLoadSound;

	/** The tray tipping a rocket into the breech, after a shot or in a reload. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath LauncherFeedSound;

	/** Taking a launcher, or rockets for one (taker only). */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath LauncherPickupSound;

	/** The motor; loops, and follows the rocket. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath RocketFlightSound;

	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath RocketExplosionSound;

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

	/** In the lobby, when someone joins. Heard even with the game in the background, as is the next. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath LobbyJoinSound;

	/** In the lobby, when the other player gets ready and when the match starts. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath LobbyReadySound;

	/** Behind the main menu and the lobby, over and over. Made in monody; see scripts/audio/loop_menu_music.py. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath MenuMusic;

	/** 0 turns it off. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (ClampMin = "0"))
	float MenuMusicVolume = 0.7f;

	// Short pieces of music at moments of a match that everyone knows about anyway (UMatchMusicSubsystem). Made in monody; see scripts/audio/cut_match_cues.py.

	/** Its last beat, CountdownCueLeadSeconds in, is the start of play. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath CountdownCue;

	/** How long before play the countdown's cue starts. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (ClampMin = "0", Units = "s"))
	float CountdownCueLeadSeconds = 3.f;

	/** How far into the countdown's cue the announcer says the game mode, once the music's ending has been heard. Done by 5.5 s, when footsteps count again. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (ClampMin = "0", Units = "s"))
	float CountdownLineSeconds = 5.f;

	/** The first time in a match that someone needs only one more kill. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath MatchPointCue;

	/** How far into it the announcer says so, as the music fades. Done by 4.5 s, when footsteps count again. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (ClampMin = "0", Units = "s"))
	float MatchPointLineSeconds = 3.2f;

	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath VictoryCue;

	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (AllowedClasses = "/Script/Engine.SoundBase"))
	FSoftObjectPath DefeatCue;

	/** Of all of them. 0 turns them off. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (ClampMin = "0"))
	float MatchMusicVolume = 1.f;

	/** Of every map's ambience. What there is to hear is in Maps. The sounds are made so that footsteps stand out at 1 (scripts/audio/make_ambience.py). 0 turns it off. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (ClampMin = "0"))
	float AmbienceVolume = 1.f;

	/** What the announcer says: about what a player did to them and nobody else, and about the match to everyone (ASweepSnipePlayerController::Announce). The sounds' own concurrency and priority decide what's heard when two come together. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio")
	TMap<EAnnouncement, FAnnouncerLines> AnnouncerLines;

	/** Of all of them. 0 turns the announcer off. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (ClampMin = "0"))
	float AnnouncerVolume = 1.f;

	/** How long after what it's about a line starts, to come out from under the shot or explosion. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (ClampMin = "0", Units = "s"))
	float AnnouncerDelaySeconds = 0.3f;

	// ---- Voice ----
	// Voice chat carries as far as a voice would, so opponents nearby hear it too. In the lobby and once a match is over,
	// everyone hears everyone.

	/** Players this close are heard at full volume. */
	UPROPERTY(Config, EditAnywhere, Category = "Voice", meta = (ClampMin = "0", Units = "m"))
	float VoiceFullVolumeMetres = 5.f;

	/** Beyond this they aren't heard, and the server doesn't pass on what they say. */
	UPROPERTY(Config, EditAnywhere, Category = "Voice", meta = (ClampMin = "1", Units = "m"))
	float VoiceRangeMetres = 40.f;

	// ---- Debug ----

	/** How long the shot debug view (ss.Debug.Shots) keeps each shot on screen. */
	UPROPERTY(Config, EditAnywhere, Category = "Debug", meta = (ClampMin = "0", Units = "s"))
	float DebugDrawSeconds = 6.f;

	// ---- Derived values ----

	float WuToCm(float Wu) const { return Wu * CmPerWorldUnit; }
	float CmToWu(float Cm) const { return Cm / CmPerWorldUnit; }
	float SimTickSeconds() const { return 1.f / FMath::Max(SimTickRateHz, 1.f); }
	float HitscanRangeCm() const { return WuToCm(HitscanRangeWU); }
	float ProjectileSpeedCm() const { return WuToCm(ProjectileSpeedWU); }
	float MaxRangeCm() const { return WuToCm(MaxRangeWU); }
	/** Whole simulation ticks that take at least this long. */
	int32 ToTicks(float Seconds) const { return FMath::Max(1, FMath::CeilToInt(Seconds * SimTickRateHz - KINDA_SMALL_NUMBER)); }
};

# Particle effects

Most effects are C++ (`Effects/`): trails, smoke, blood, flashes. These are Niagara, the engine's particle system:

| Effect | When | |
|---|---|---|
| `NS_BulletImpact` | A bullet hits or bounces off stone or concrete | A glint, a few sparks, dust |
| `NS_ImpactMetal`, `NS_ImpactWood`, `NS_ImpactEarth` | The same, on [other surfaces](surfaces.md) | Many sparks; splinters; soil |
| `NS_ShieldHit` | A shield takes a hit and holds | A small ring and arcs along it, where it was hit |
| `NS_ShieldBreak` | A shield breaks | A ring as tall as the body, and shards |
| `NS_VentSpray` | A vent throws someone, on [Spillway](spillway.md) | Water, the way they go |
| `NS_DrainFroth` | Always, on the pools at the bottom of Spillway's drains | Froth and drops thrown up where the water lands, and mist rolling up the shaft. It stays below the walkways, so nobody can hide in it |

## Rules

- **Nothing hides a player.** What's big is faint, and what's bright is small and gone in a few tenths of a second.
- **A breaking shield has to be plain from across the map,** as the next hit anywhere counts. It's pale green-blue: not a grenade's blue, nor either team's colour.
- **Nobody sees their own shield's,** which would be in their eyes. The HUD and the sounds tell them.
- **Shields draw blood as well,** as [anything that does damage does](sweep-sniping.md).
- **Only on players' machines,** and not on the way to another moment of a replay. A jump clears them.
- **What a map has all the time is the same at both ends.**

## How it works

- **They're made by a script:** `.\scripts\create-effects.ps1` runs `scripts/editor/create_effects.py`, where all of an effect can be read: how many particles, and HLSL for what each starts with and does. **Change that, never the asset in the editor,** or the next run undoes it.
- `scripts/editor/niagara_tools.py` does the building, with the engine's `NiagaraToolsets` plugin. That's experimental and off in the project: the script turns it on for its own run. Each engine update may break it. The effects don't need it.
- **The editor runs twice,** because what the plugin has just edited is saved with an older compile of it (5.9.0): some emitters then play as their template, as white blobs. The second run compiles everything and saves it again.
- `UParticleEffectsSubsystem` (`Effects/ParticleEffects`) loads them with the level and plays them. `Multicast_HitCue` says what a hit did to a shield. What a map has all the time is in `FPlayableMap::Effects`.
- **A shield's effects move with whoever wears it:** their particles are placed from the effect's owner each frame, not once.
- The test `SweepSnipe.Effects.Particles` checks that they're compiled and take what C++ gives them. It can't run them, as tests have no graphics: the script's second run checks that what should go on for ever does.

## Cost

At Ultra, 2560 x 1440, on an RTX 4090: nothing measurable on Drydock, and 0.1 ms on Spillway. One run each.

## Local fog

Ropeway's cloud and Spillway's drains have the engine's local fog volumes: balls of fog, placed by `scripts/editor/place_local_fog.py`, which has all their numbers. **Change those, not the actors,** and run it again after rebuilding either map.

- **It's never between two players.** Each map's fog ends below the lowest place one can stand on, and the script refuses any that reaches higher.
- **It's the same at every graphics quality,** unlike volumetric fog, which Low and Medium turn off.
- **Nothing shades it,** so there are no shafts of light in it. Those take volumetric fog, as Drydock has.
- **Particles and other translucent things aren't fogged** (`r.LocalFogVolume.ApplyOnTranslucent` is off), so the froth in the drains shows through it.
- It starts 1 m from the camera, not the engine's 10 (`DefaultEngine.ini`), so that the death camera gets it too.
- **Cost:** nothing measurable on either map, at Ultra, 2560 x 1440, on an RTX 4090 (two runs each, before and after). With the screen full of it, as when falling, it wasn't measured.

## When to use Niagara

For many particles, or ones that should take the light where they are. A few soft puffs are as easy in C++ (`Effects/PlasmaSmoke`), where they can be tested.

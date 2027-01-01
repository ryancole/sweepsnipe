# Ropeway

The third map: the top of a derelict cableway, on two sandstone mesas above a sea of cloud. High, open and vertical, with long lines of sight that something keeps crossing. An original design: its layout, buildings, look and sounds are our own.

## Layout

About 116 m by 60 m, and it matches itself turned 180 degrees, as duels need. A red flag flies in the west, a blue one in the east. Each side has:

| Place | Height | What it's for |
|---|---|---|
| Winding house | 0 m, roof 3.9 m | Windows and a roof over the chasm. The start is behind it |
| Shoulder | 3 m | A waiting shelter, and the high end of one footbridge |
| Ledge | -5 m | Below the terrace, by a broad ramp or a stair. The causeway to the Stack |
| Far corner | 0 m | The low end of the other footbridge |

**Three ways across:** a footbridge at either end, 3 m higher at one side than the other, and the causeways over the Stack, the rock in the middle. The Stack is low and overlooked from all round, so the rocket launcher lies there. Plates half-way over each footbridge keep anyone from shooting along all of it.

## Falling

- **Past the edge is death,** at the map's Kill Z, 8 m down and 3 m below the lowest ground, so as soon as there's no way back. There are no invisible walls.
- **The death camera follows your body down,** to where it comes to rest, half sunk in the cloud. Corpses fall on past the Kill Z for that, and the cloud stops nothing else: not shots, nor cameras.
- **Whoever last hurt you gets the kill,** with what they did it with, unless you've fully recovered since. So jumping doesn't deny one. Otherwise it's nobody's: a death, and no point for the opponent.
- It works on any map with a Kill Z: `ASweepSnipeCharacter::FellOutOfWorld` calls `UVitalsComponent::ApplyFall`.
- **A launcher dropped in a fall is gone.** The map's own comes back at its usual time.
- Bots keep to ground they can walk on, but a fight still sends one over the edge now and then.

## Cable cars

- `ARopeway` moves eight of them round a closed rope for ever, at 2.5 m/s. They stop bullets, rockets and grenades, so they cut the lines of sight between the mesas as they pass.
- **Nothing replicates.** Where they are follows from the server's clock. A shot is checked against where a car is when the server gets it, not rewound, so with lag one can stop a shot that only just looked clear.
- **Nobody can ride them:** the rope is meant to stay out of a jump's reach. Check that again after moving the rope or the ground near it.
- The terminals where they turn round are out of reach and have no collision.
- The cars pass between a tower's two masts, and their arms go round the outside of the wheels that carry the rope. Keep both in mind when changing the towers, the cars or the way they go round.

Their number and speed are initial values, to tune by play.

## Look

- **What's drawn is finer than what it collides with,** and keeps to it wherever one can stand. Steps are drawn half above and half below the plain ramp they collide as. The rock stands out or lies back by up to 0.8 m, but only below the edge.
- **The mesas and the Stack are hidden meshes that collide** (`MesaSolid`, `StackSolid`), drawn in pieces. Without a mesh of their own, navigation would overlook them.
- **The cloud lights itself,** so nothing throws a hard shadow on it, and the rock fades into it at its foot.
- **Banks of [local fog](effects.md#local-fog) lie in the cloud,** so that the cliffs, the towers and the fallen sink into it rather than meet a surface.
- **Grass and sage stay below the knee,** so that they hide nobody, and stop nothing.

## Making it

1. The scripts in `scripts/blender/props/` for `sandstone_boulders`, `rope_drum` and `freight_crate`, then `scripts/editor/create_props.py`, make its loose props. Other maps can place them too.
2. `scripts/blender/create_ropeway.py` models the rest and writes `etc/art/ropeway`.
3. In the editor, in one session: `scripts/editor/create_ropeway_map.py`, `place_pickups.py`, `place_local_fog.py`, `place_respawn_points.py`. In a new session, the last can fail with "no ground" if it runs as soon as the map has loaded. The map uses Drydock's and Farfield's textures.
4. `scripts/audio/make_ambience.py` and `scripts/editor/import_ambience.py` make its sounds: see [ambience.md](ambience.md).

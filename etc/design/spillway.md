# Spillway

The fourth map: the overflow works of a mountain reservoir, on a cold morning. Two round shafts swallow the water, a road winds between them, and vents in the walkways throw people over it all. An original design: its layout, buildings, look and sounds are our own.

## Layout

About 124 m by 52 m, and it matches itself turned 180 degrees, as duels need. Plum paint marks the west, lime the east. Each side has:

| Place | Height | What it's for |
|---|---|---|
| Shore | 0 m | A terrace under the cliff. The start is behind the gatehouse |
| Gatehouse | 0 m, roof 4.3 m | Windows over the water, and a roof reached by a ramp at the back |
| Walkway | -4 m | A ring round the drain, by a ramp from the shore. It has two vents |
| Valve platform | 3 m | By a footbridge from the shore, or a ramp from the middle |

**Three ways across:** the crest road, which bends so that nobody sees along all of it; the walkways, joined by an open gallery under the tower; and the valve platforms, by footbridge and ramp. All meet at the intake tower in the middle, whose room has four doors and four windows.

**The rocket launcher lies on the tower's roof,** 5 m up, which only the vents reach.

## Vents

- **Walking onto one throws you to a fixed place:** from each walkway, one to the tower's roof and one to the *other* side's valve platform. Both take about 2.5 s, in full view, and everyone hears them.
- **You can steer a little in the air,** as after a jump, and shoot. Enough steering misses the target. A melee lunge ends the throw's speed.
- **No corrections with lag:** the throw is part of the predicted movement (`USweepSnipeMovementComponent`), worked out on client and server alike from where the player stands. `ASurgeVent` holds the target and how high the arc rises. It replicates only so that others hear it.
- **Bots use them:** `UBotNavigationSubsystem` adds a one-way link for each vent to the navigation it builds, and one from the roof back down to the deck (`DropFrom`, `DropTo`), as they never look for drops themselves.
- Their targets, heights and width (`Radius`) are initial values, to tune by play.

## Falling

Into the reservoir or down a drain is death, at the Kill Z, as the feet reach the water. Everything else is as on [Ropeway](ropeway.md#falling). Bodies float.

## Making it

1. `scripts/blender/create_spillway.py` models it and writes `etc/art/spillway`. `map_parts.py` and `rock_parts.py` beside it have the shapes, for other maps too.
2. In the editor, in one session: `scripts/editor/create_spillway_map.py`, `place_pickups.py`, `place_local_fog.py`, `place_respawn_points.py`. The map borrows concrete and steel from Drydock, and the water's from Farfield. Its props are modelled by the scripts in `scripts/blender/props` and imported by `scripts/editor/create_props.py`, which go first.
3. `scripts/create-effects.ps1` makes the vents' spray and the froth in the drains: see [effects.md](effects.md). The mist that stands in them is [local fog](effects.md#local-fog).
4. `scripts/audio/make_ambience.py` and `scripts/editor/import_ambience.py` make its sounds and the vents': see [ambience.md](ambience.md).

**What's drawn and what collides are apart:** chamfers, frames, pipes and rubble never catch a player or a shot. Behind the terrace, the cliff keeps plain folds up to 3 m, where people walk, and its first ledges are out of reach. Above that, and beyond the terrace, it collides as it looks.

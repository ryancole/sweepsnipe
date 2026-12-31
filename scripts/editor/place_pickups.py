"""Places the pickups on every map, sticky grenades (AGrenadePickup) and rocket launchers (ALauncherPickup), and saves the maps.

Run inside the editor (Python) with no unsaved changes. It replaces only the pickups and leaves the rest of each map
alone, so rerun it after changing the positions here or rebuilding a map with its create script. To do some of the maps
only, set ONLY to their paths before running it.
"""
import unreal

M = 100.0  # cm per metre
LIFT = 0.09  # Half a grenade's drawn size, so it sits on the ground.
LAUNCHER_LIFT = 0.16  # From a launcher's grip to its left side, which it lies on.


def pair(x, y, z=0.0):
    """Two side by side."""
    return [(x, y - 0.3, z), (x, y + 0.3, z)]


def rotated(points):
    """Points and their copies rotated 180 degrees about the centre (every map's symmetry)."""
    return points + [(-x, -y, z) for x, y, z in points]


# Ground positions in metres, and seconds until a taken one comes back (negative: the game setting).
GRENADES = {
    # A pair inside each workshop door; contested: on each catwalk, under the hull and on its deck.
    "/Game/Maps/Drydock": (rotated([(-33.3, 21.6, 0), (-33.3, 22.2, 0), (-52, -24, 6), (-6, 0, -2.5), (-2.6, -11, 4.8)]), -1.0),
    # A pair inside each station; contested: in each gallery, on each bench, in the dish and in the cabin over it.
    "/Game/Maps/Farfield": (rotated(pair(-69, -4, 4.06) + [(-32.5, 36, 0.06), (-36, -31, 7.07), (-2.5, 0, -3.42), (0, 1.2, 3.42)]), -1.0),
    # A pair inside each winding house; contested: on each house's roof, on each ledge, half-way over each footbridge.
    "/Game/Maps/Ropeway": (rotated(pair(-44, 5.5, 0.15) + [(-37, 2, 3.85), (-21, 9.5, -5.0), (0, 22, 1.58)]), -1.0),
    # A pair inside each gatehouse; contested: on each valve platform, under the tower's deck and inside the tower.
    "/Game/Maps/Spillway": (rotated(pair(-47.5, 4, 0.06) + [(-12.5, -22.5, 3), (4.5, 5, -4), (-1.9, 1.9, 0)]), -1.0),
}

# One launcher each, in the middle, where whoever goes for it can be seen from the most places. (x, y, z, yaw).
LAUNCHERS = {
    "/Game/Maps/Drydock": [(0, 0, -2.5, 90)],  # In the slip, right under the keel.
    "/Game/Maps/Farfield": [(0, 0, 3.42, 0)],  # In the cabin half-way along the bridge, between its grenades.
    "/Game/Maps/Ropeway": [(0, 0, -4.45, 90)],  # On the Stack, the rock in the middle of the chasm.
    "/Game/Maps/Spillway": [(0, 0, 5, 90)],  # On the intake tower's roof, which only the vents reach.
}

level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
grenade_class = unreal.load_class(None, "/Script/SweepSnipe.GrenadePickup")
launcher_class = unreal.load_class(None, "/Script/SweepSnipe.LauncherPickup")

counts = []
for map_path, (points, respawn_seconds) in GRENADES.items():
    if map_path not in globals().get("ONLY", GRENADES):
        continue
    if not level_editor.load_level(map_path):
        raise RuntimeError(f"Couldn't load {map_path}")
    for actor in actors.get_all_level_actors():
        if actor.get_class() in (grenade_class, launcher_class):
            actors.destroy_actor(actor)
    for index, (x, y, z) in enumerate(points):
        actor = actors.spawn_actor_from_class(grenade_class, unreal.Vector(x * M, y * M, (z + LIFT) * M), unreal.Rotator(0, 0, 0))
        actor.set_actor_label(f"GrenadePickup{index}")
        actor.set_folder_path("Gameplay/Grenades")
        actor.set_editor_property("respawn_seconds", respawn_seconds)
    for index, (x, y, z, yaw) in enumerate(LAUNCHERS[map_path]):
        actor = actors.spawn_actor_from_class(launcher_class, unreal.Vector(x * M, y * M, (z + LAUNCHER_LIFT) * M), unreal.Rotator(roll=-90, pitch=0, yaw=yaw))
        actor.set_actor_label(f"LauncherPickup{index}")
        actor.set_folder_path("Gameplay/Launchers")
    if not level_editor.save_current_level():
        raise RuntimeError(f"Couldn't save {map_path}")
    counts.append(f"{map_path} {len(points)} grenades, {len(LAUNCHERS[map_path])} launchers")

RESULT = "Pickups placed: " + ", ".join(counts)
unreal.log(RESULT)
RESULT

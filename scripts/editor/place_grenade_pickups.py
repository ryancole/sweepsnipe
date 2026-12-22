"""Places the sticky grenade pickups (AGrenadePickup) on every map, and saves the maps.

Run inside the editor (Python) with no unsaved changes. It replaces only the pickups and leaves the rest of each map
alone, so rerun it after changing the positions here or rebuilding a map with its create script. To do some of the maps
only, set ONLY to their paths before running it.
"""
import unreal

M = 100.0  # cm per metre
LIFT = 0.09  # Half the pickup's drawn size, so it sits on the ground.


def pair(x, y, z=0.0, along_y=True):
    """Two side by side."""
    dx, dy = (0.0, 0.3) if along_y else (0.3, 0.0)
    return [(x - dx, y - dy, z), (x + dx, y + dy, z)]


def rotated(points):
    """Points and their copies rotated 180 degrees about the centre (the Duel, Drydock and Farfield maps' symmetry)."""
    return points + [(-x, -y, z) for x, y, z in points]


def mirrored(points):
    """Points and their mirror images across x = 0 (the Basin map's symmetry)."""
    return points + [(-x, y, z) for x, y, z in points]


# Ground positions in metres, and seconds until a taken one comes back (negative: the game setting).
MAPS = {
    # A pair behind each end's far cover, and one either side of the central block.
    "/Game/Maps/Duel": (rotated(pair(-46.5, -8) + [(0, -4.5, 0.04)]), -1.0),  # On the 0 m marker, 4 cm high.
    # A pair behind each side's south cover; contested: under both bridges, on the ridge and in the colonnade.
    "/Game/Maps/Basin": (mirrored(pair(-21.5, -16)) + [(0, 8, -3), (0, -8, -3)]
                         + pair(0, 28, 2, along_y=False) + pair(0, -30, 0, along_y=False), -1.0),
    # A pair inside each workshop door; contested: on each catwalk, under the hull and on its deck.
    "/Game/Maps/Drydock": (rotated([(-33.3, 21.6, 0), (-33.3, 22.2, 0), (-52, -24, 6), (-6, 0, -2.5), (-2.6, -11, 4.8)]), -1.0),
    # A pair inside each station; contested: in each gallery, on each bench, in the dish and in the cabin over it.
    "/Game/Maps/Farfield": (rotated(pair(-69, -4, 4.06) + [(-32.5, 36, 0.06), (-36, -31, 7.07), (-2.5, 0, -3.42), (0, 1.2, 3.42)]), -1.0),
    # Either side of the player start, back quickly for practice.
    "/Game/Maps/Range": (pair(-5, -3) + pair(-5, 3), 5.0),
}

level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
pickup_class = unreal.load_class(None, "/Script/SweepSnipe.GrenadePickup")

counts = []
for map_path, (points, respawn_seconds) in MAPS.items():
    if map_path not in globals().get("ONLY", MAPS):
        continue
    if not level_editor.load_level(map_path):
        raise RuntimeError(f"Couldn't load {map_path}")
    for actor in actors.get_all_level_actors():
        if actor.get_class() == pickup_class:
            actors.destroy_actor(actor)
    for index, (x, y, z) in enumerate(points):
        actor = actors.spawn_actor_from_class(pickup_class, unreal.Vector(x * M, y * M, (z + LIFT) * M), unreal.Rotator(0, 0, 0))
        actor.set_actor_label(f"GrenadePickup{index}")
        actor.set_folder_path("Gameplay/Grenades")
        actor.set_editor_property("respawn_seconds", respawn_seconds)
    if not level_editor.save_current_level():
        raise RuntimeError(f"Couldn't save {map_path}")
    counts.append(f"{map_path} {len(points)}")

RESULT = "Grenade pickups placed: " + ", ".join(counts)
unreal.log(RESULT)
RESULT

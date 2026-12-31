"""Places the respawn points (PlayerStarts tagged Respawn) on every map, and saves the maps.

Run inside the editor (Python) with no unsaved changes. It replaces only the respawn points and leaves the rest of each
map alone, so rerun it after changing the positions here or rebuilding a map with its create script. To do some of the
maps only, set ONLY to their paths before running it; to check positions without saving, set DRY_RUN.

Which one a player gets is up to the game: see etc/design/spawning.md. As in Halo 3, there should be many of them, spread
evenly, the same for both sides, never against a wall or in the middle of the open, and looking toward the fight.
"""
import math

import unreal

M = 100.0  # cm per metre
RADIUS, HALF_HEIGHT = 40.0, 92.0  # PlayerStart's capsule, a little more than a player's.
APART = 4.0  # Metres to keep between them.
ROOM = 6.0  # Metres of clear view wanted ahead.

# For the west side, in metres; the east gets the same, rotated 180 degrees about the centre. The height only has to be
# between the ground meant and whatever is over it: they're set down on what's below. None is open sky.
MAPS = {
    "/Game/Maps/Drydock": [
        (-53, -10, 4), (-53, 10, 4),  # Both ends of the quay.
        (-47.5, -25, 7.5), (-27, -28.9, 7.5),  # The crane landing and along the catwalk.
        (-50, -25, 2), (-25, -29.3, 2),  # Under them.
        (-35, 27, 2), (-23.5, 28, 2), (-35, 28, 6),  # The workshop, and its roof.
        (-52, 27, 2), (-10.5, 28, 2),  # Past either end of the workshop.
    ],
    "/Game/Maps/Farfield": [
        (-80, -20, None), (-74.5, 4, 6), (-77, 16, None),  # Beside, in and behind the station.
        (-71, 37, None), (-57, 30, None), (-53, 15, None),  # Below the plateau, on the gallery's side.
        (-46, 36, 2), (-25, 36, 2),  # The gallery.
        (-62, -38, None), (-41, -33, None), (-26, -36.5, None),  # Along the bench.
        (-52, -20, None),  # Under it.
    ],
    # North is -y here. In the open they're given a height under any roof or bridge that's near.
    "/Game/Maps/Ropeway": [
        (-54, -14.5, 2.5), (-46.5, -19.5, 2.5), (-39, -20.5, 5),  # Behind the shoulder and on its slope.
        (-28.5, -24, 5), (-24, -14.5, 5),  # In the shelter, and before it.
        (-42.5, 5.8, 2.5), (-44.5, -7, 6),  # In the winding house, and on its roof.
        (-54.5, 5, 2.5), (-48, 15.5, 2.5), (-41, 24, 2.5), (-29.5, 23.5, 2.5),  # Behind the house and along the south.
        (-22.2, 12, -2),  # The ledge's far end.
    ],
    # North is -y here too.
    "/Game/Maps/Spillway": [
        (-59.5, -16, 2.5), (-52.5, -14.5, 2.5), (-44.5, -23, 2.5), (-39.5, -17.5, 2.5),  # Along the north of the shore.
        (-47.5, 7, 2.5), (-52.5, 0.5, 6),  # In the gatehouse, and on its roof.
        (-43, -4, 2.5), (-42.5, 5.5, 2.5),  # Before it.
        (-59, 8, 2.5), (-53.5, 14, 2.5), (-44, 22.5, 2.5),  # Behind it and along the south.
        (-15.5, -20.8, 5),  # The valve platform.
    ],
}

level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
BLOCKERS = [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1]  # WorldStatic.
NO_DEBUG = unreal.DrawDebugTrace.NONE


def trace(start, end):
    """The first thing in the way: (distance, location, normal) in cm, or None."""
    hit = unreal.SystemLibrary.line_trace_single_for_objects(editor.get_editor_world(), start, end, BLOCKERS, False, [], NO_DEBUG, True)
    if not hit:
        return None
    parts = hit.to_tuple()
    return parts[3], parts[5], parts[7]


def stand(x, y, z):
    """Where a PlayerStart stands at a spot, or why it can't."""
    top = unreal.Vector(x * M, y * M, (60.0 if z is None else z) * M)
    ground = trace(top, top - unreal.Vector(0, 0, 80 * M))
    if not ground:
        return None, "no ground"
    if ground[2].z < 0.85:
        return None, f"too steep ({ground[2].z:.2f})"
    at = ground[1] + unreal.Vector(0, 0, HALF_HEIGHT + 4)
    # On a slope the capsule's edge is lower than the ground beside it, so check it a step up.
    if unreal.SystemLibrary.capsule_overlap_components(editor.get_editor_world(), at + unreal.Vector(0, 0, 15), RADIUS, HALF_HEIGHT - 5, BLOCKERS,
                                                       unreal.PrimitiveComponent, []):
        return None, f"no room at height {ground[1].z / M:.2f}"
    return at, ""


def look(at):
    """The yaw nearest to facing the centre with a clear view."""
    middle = math.degrees(math.atan2(-at.y, -at.x))
    eye = at + unreal.Vector(0, 0, 60)
    best, best_room = middle, -1.0
    for turn in (0, 20, -20, 40, -40, 60, -60, 90, -90, 120, -120):
        yaw = math.radians(middle + turn)
        hit = trace(eye, eye + unreal.Vector(math.cos(yaw), math.sin(yaw), 0) * ROOM * M)
        room = hit[0] if hit else ROOM * M
        if room > best_room + 1:
            best, best_room = middle + turn, room
    return best


report = []
for map_path, west in MAPS.items():
    if map_path not in globals().get("ONLY", MAPS):
        continue
    if not level_editor.load_level(map_path):
        raise RuntimeError(f"Couldn't load {map_path}")
    for actor in actors.get_all_level_actors():
        if isinstance(actor, unreal.PlayerStart) and str(actor.get_editor_property("player_start_tag")) == "Respawn":
            actors.destroy_actor(actor)
    placed, problems = [], []
    for x, y, z in west + [(-x, -y, z) for x, y, z in west]:
        at, problem = stand(x, y, z)
        if not problem and any((at - other).length() < APART * M for other, _ in placed):
            problem = "too close to another"
        if problem:
            problems.append(f"({x}, {y}, {z}): {problem}")
        else:
            placed.append((at, look(at)))
    report.append(f"{map_path}: {len(placed)} placed" + "".join(f"\n  {p}" for p in problems))
    if globals().get("DRY_RUN"):
        report += [f"  {at.x / M:.1f} {at.y / M:.1f} {at.z / M - 0.96:.2f} yaw {yaw:.0f}" for at, yaw in placed]
        continue
    if problems:
        raise RuntimeError("\n".join(report))
    for index, (at, yaw) in enumerate(placed):
        actor = actors.spawn_actor_from_class(unreal.PlayerStart, at, unreal.Rotator(roll=0, pitch=0, yaw=yaw))
        actor.set_actor_label(f"Respawn{index}")
        actor.set_folder_path("Gameplay/Respawns")
        actor.set_editor_property("player_start_tag", "Respawn")
    if not level_editor.save_current_level():
        raise RuntimeError(f"Couldn't save {map_path}")

RESULT = "\n".join(report)
unreal.log(RESULT)
RESULT

"""Build the greybox Basin map (/Game/Maps/Basin) in the Unreal Editor.

Run inside the editor (Python). Re-running rebuilds the map from scratch; run place_grenade_pickups.py after it.
No logic is placed in the map: it holds
geometry, lights and two player starts tagged Slot0 and Slot1, and its World Settings select ASweepSnipeDuelGameMode.

An original two-base arena, 120 m x 70 m, mirrored across x = 0 so both bases match. Each base is a raised platform
with a screened spawn, ramps down to the floor and a high sniper perch in its north corner. Routes between them:

- Middle: a sunken basin, 3 m deep, crossed north-south by two narrow bridges that meet at a plinth around a tall core
  (the core blocks the spawn-to-spawn line). Ramps lead down into the basin from east and west.
- North: an open raised ridge with rocks and thin pillars to sweep past, overlooked by both perches.
- South: an enclosed colonnade whose inner wall has slit windows at head height onto the middle.
"""

import math

import unreal

MAP_PATH = "/Game/Maps/Basin"
CUBE = "/Engine/BasicShapes/Cube.Cube"
GRID_MATERIAL = "/Engine/EngineMaterials/WorldGridMaterial.WorldGridMaterial"
M = 100.0  # cm per metre
HALF_LENGTH = 60.0
HALF_WIDTH = 35.0
WALL_HEIGHT = 12.0
BASIN_DEPTH = 3.0
BASIN_HALF_X = 14.0
BASIN_HALF_Y = 12.0
BASE_HEIGHT = 3.0
PERCH_HEIGHT = 7.0
RIDGE_HEIGHT = 2.0
HALL_HEIGHT = 4.0
HALL_INNER_Y = -22.0  # Centre line of the colonnade's inner (windowed) wall.
HALL_HALF_X = 34.0

level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
    level_editor.load_level(MAP_PATH)
    for actor in actors.get_all_level_actors():
        actors.destroy_actor(actor)
else:
    level_editor.new_level(MAP_PATH, False)

cube_mesh = unreal.load_asset(CUBE)
grid = unreal.load_asset(GRID_MATERIAL)


def block(label, center_m, size_m, yaw=0.0, pitch=0.0, folder="Geometry"):
    """A greybox cube. center and size in metres; z of center is its middle."""
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*[c * M for c in center_m]), unreal.Rotator(0, pitch, yaw))
    comp = actor.static_mesh_component
    comp.set_static_mesh(cube_mesh)
    comp.set_material(0, grid)
    actor.set_actor_scale3d(unreal.Vector(*size_m))  # The cube is 1 m.
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    return actor


def box(label, x_range, y_range, z_range, folder="Geometry"):
    """A block given by its extents in metres."""
    (x0, x1), (y0, y1), (z0, z1) = x_range, y_range, z_range
    return block(label, ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), (x1 - x0, y1 - y0, z1 - z0), folder=folder)


def mirrored_box(label, x_range, y_range, z_range):
    """A box on the west (A) side and its mirror image across x = 0 on the east (B) side."""
    x0, x1 = x_range
    box(f"{label}_A", (x0, x1), y_range, z_range)
    box(f"{label}_B", (-x1, -x0), y_range, z_range)


def ramp(label, low, high, width, thickness=0.4):
    """A walkable slab whose top surface runs from point low to point high (x, y, z in metres)."""
    dx, dy, dz = (h - l for h, l in zip(high, low))
    run = math.hypot(dx, dy)
    yaw = math.atan2(dy, dx)
    pitch = math.atan2(dz, run)
    length = math.hypot(run, dz) + 0.6  # A little overlap at both ends so there's no seam to trip on.
    # Drop the centre along the slab's normal so its top surface, not its middle, lies on the line.
    normal = (-math.sin(pitch) * math.cos(yaw), -math.sin(pitch) * math.sin(yaw), math.cos(pitch))
    mid = [(l + h) / 2 - n * thickness / 2 for l, h, n in zip(low, high, normal)]
    return block(label, mid, (length, width, thickness), yaw=math.degrees(yaw), pitch=math.degrees(pitch))


def mirrored_ramp(label, low, high, width):
    ramp(f"{label}_A", low, high, width)
    ramp(f"{label}_B", (-low[0], low[1], low[2]), (-high[0], high[1], high[2]), width)


def mirrored_pillar(label, x, y, base_z, height, side=0.6):
    mirrored_box(label, (x - side / 2, x + side / 2), (y - side / 2, y + side / 2), (base_z, base_z + height))


# Floor, 4 m thick, around the basin's hole; the basin floor; the outer walls.
FLOOR_EDGE_X = HALF_LENGTH + 5
FLOOR_EDGE_Y = HALF_WIDTH + 5
mirrored_box("Floor", (-FLOOR_EDGE_X, -BASIN_HALF_X), (-FLOOR_EDGE_Y, FLOOR_EDGE_Y), (-4, 0))
box("FloorNorth", (-BASIN_HALF_X, BASIN_HALF_X), (BASIN_HALF_Y, FLOOR_EDGE_Y), (-4, 0))
box("FloorSouth", (-BASIN_HALF_X, BASIN_HALF_X), (-FLOOR_EDGE_Y, -BASIN_HALF_Y), (-4, 0))
box("BasinFloor", (-BASIN_HALF_X, BASIN_HALF_X), (-BASIN_HALF_Y, BASIN_HALF_Y), (-4, -BASIN_DEPTH))
box("WallNorth", (-HALF_LENGTH - 1, HALF_LENGTH + 1), (HALF_WIDTH, HALF_WIDTH + 1), (0, WALL_HEIGHT))
box("WallSouth", (-HALF_LENGTH - 1, HALF_LENGTH + 1), (-HALF_WIDTH - 1, -HALF_WIDTH), (0, WALL_HEIGHT))
mirrored_box("WallEnd", (-HALF_LENGTH - 1, -HALF_LENGTH), (-HALF_WIDTH, HALF_WIDTH), (0, WALL_HEIGHT))

# Bases: a raised platform with a spawn screen and chest-high cover either side of it.
mirrored_box("BasePlatform", (-HALF_LENGTH, -46), (-18, 18), (0, BASE_HEIGHT))
mirrored_box("SpawnScreen", (-48, -47), (-4, 4), (BASE_HEIGHT, BASE_HEIGHT + 3))
for side, (y0, y1) in (("N", (5, 8)), ("S", (-8, -5))):
    mirrored_box(f"BaseParapet{side}", (-47, -46), (y0, y1), (BASE_HEIGHT, BASE_HEIGHT + 1.2))
# Ramps off the platform: two toward the middle, one south toward the colonnade.
for side, y in (("N", 12), ("S", -12)):
    mirrored_ramp(f"BaseRamp{side}", (-38, y, 0), (-46, y, BASE_HEIGHT), 5)
mirrored_ramp("BaseRampHall", (-50, -26, 0), (-50, -18, BASE_HEIGHT), 4)

# Sniper perch in each base's north corner, reached by a ramp along the platform.
mirrored_box("Perch", (-HALF_LENGTH, -52), (18, 28), (0, PERCH_HEIGHT))
mirrored_box("PerchParapet", (-52.5, -52), (18.5, 27.5), (PERCH_HEIGHT, PERCH_HEIGHT + 1))
mirrored_ramp("PerchRamp", (-54, 8.5, BASE_HEIGHT), (-54, 18, PERCH_HEIGHT), 3)

# Middle: bridges over the basin meet at a plinth around a tall core; ramps lead down into the basin.
box("Plinth", (-3, 3), (-3, 3), (-BASIN_DEPTH, 0))
box("Core", (-1, 1), (-1, 1), (0, 6))
box("BridgeNorth", (-1.5, 1.5), (3, BASIN_HALF_Y), (-0.5, 0))
box("BridgeSouth", (-1.5, 1.5), (-BASIN_HALF_Y, -3), (-0.5, 0))
mirrored_ramp("BasinRamp", (-6, 0, -BASIN_DEPTH), (-BASIN_HALF_X, 0, 0), 5)
for side, y in (("N", 7), ("S", -7)):
    mirrored_box(f"BasinCover{side}", (-8.5, -7.5), (y - 2, y + 2), (-BASIN_DEPTH, -BASIN_DEPTH + 1.2))

# Open ground around the basin.
box("Monolith", (-2, 2), (15.5, 18.5), (0, 5))
mirrored_box("LowCoverSouth", (-20.5, -19.5), (-18.5, -13.5), (0, 1.2))
mirrored_box("LowCoverNorth", (-26, -22), (5.5, 6.5), (0, 1.2))
for i, (x, y) in enumerate(((-30, 0), (-34, -12), (-32, 14))):
    mirrored_pillar(f"MidPillar{i}", x, y, 0, 4)

# North: an open ridge with ramps at both ends and two down toward the middle.
box("Ridge", (-36, 36), (22, HALF_WIDTH), (0, RIDGE_HEIGHT))
mirrored_ramp("RidgeRampEnd", (-42, 28.5, 0), (-36, 28.5, RIDGE_HEIGHT), 8)
mirrored_ramp("RidgeRampMid", (-20, 16, 0), (-20, 22, RIDGE_HEIGHT), 4)
mirrored_box("RidgeRock", (-11.5, -8.5), (29, 31), (RIDGE_HEIGHT, RIDGE_HEIGHT + 1.5))
mirrored_box("RidgeBoulder", (-28, -26), (24, 26), (RIDGE_HEIGHT, RIDGE_HEIGHT + 2.5))
box("RidgeCentreRock", (-1.25, 1.25), (29.5, 32.5), (RIDGE_HEIGHT, RIDGE_HEIGHT + 2))
for i, (x, y) in enumerate(((-16, 24), (-5, 26))):
    mirrored_pillar(f"RidgePillar{i}", x, y, RIDGE_HEIGHT, 4)

# South: an enclosed colonnade, open at both ends, with a door in the middle of its inner wall and slit windows
# (sill 1.0 m, head 2.2 m) elsewhere, so shots through it sweep past the posts.
box("HallRoof", (-HALL_HALF_X, HALL_HALF_X), (-HALF_WIDTH, HALL_INNER_Y + 0.5), (HALL_HEIGHT, HALL_HEIGHT + 0.5))
DOOR_HALF = 1.5
WINDOW_HALF = 1.25
WINDOW_CENTRES = (5, 10, 15, 20, 25, 30)
WALL_Y = (HALL_INNER_Y - 0.5, HALL_INNER_Y + 0.5)
box("HallDoorHeader", (-DOOR_HALF, DOOR_HALF), WALL_Y, (2.6, HALL_HEIGHT))
post_start = DOOR_HALF
for i, cx in enumerate(WINDOW_CENTRES):
    mirrored_box(f"HallPost{i}", (-(cx - WINDOW_HALF), -post_start), WALL_Y, (0, HALL_HEIGHT))
    mirrored_box(f"HallSill{i}", (-(cx + WINDOW_HALF), -(cx - WINDOW_HALF)), WALL_Y, (0, 1.0))
    mirrored_box(f"HallHeader{i}", (-(cx + WINDOW_HALF), -(cx - WINDOW_HALF)), WALL_Y, (2.2, HALL_HEIGHT))
    post_start = cx + WINDOW_HALF
mirrored_box("HallPostEnd", (-HALL_HALF_X, -post_start), WALL_Y, (0, HALL_HEIGHT))
for i, x in enumerate((4, 12, 20, 28)):
    mirrored_pillar(f"HallColumn{i}", -x, -28.5, 0, HALL_HEIGHT, side=0.8)

# One start per duelist, behind each spawn screen, facing the other base.
for slot, x, yaw in ((0, -56, 0.0), (1, 56, 180.0)):
    start = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(x * M, 0, (BASE_HEIGHT + 1) * M), unreal.Rotator(0, 0, yaw))
    start.set_editor_property("player_start_tag", f"Slot{slot}")
    start.set_actor_label(f"PlayerStart_Slot{slot}")
    start.set_folder_path("Gameplay")

# Lighting.
sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 1500), unreal.Rotator(0, -40, -30))
sun.set_actor_label("Sun")
sun.get_component_by_class(unreal.DirectionalLightComponent).set_editor_property("atmosphere_sun_light", True)
sky = actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 1500))
sky.get_component_by_class(unreal.SkyLightComponent).set_editor_property("real_time_capture", True)
actors.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0))
actors.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0, 0, 0))
for a in (sun, sky):
    a.set_folder_path("Lighting")

# The duel rules for this map.
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
world.get_world_settings().set_editor_property("default_game_mode", unreal.load_class(None, "/Script/SweepSnipe.SweepSnipeDuelGameMode"))

level_editor.save_current_level()
RESULT = "Basin map built: " + MAP_PATH
unreal.log(RESULT)
RESULT

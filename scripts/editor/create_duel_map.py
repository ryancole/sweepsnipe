"""Build the greybox 1v1 duel map (/Game/Maps/Duel) in the Unreal Editor.

Run inside the editor (Python). Re-running rebuilds the map from scratch; run place_grenade_pickups.py after it.
No logic is placed in the map: it holds
geometry, lights and two player starts tagged Slot0 and Slot1 (one per duelist), and its World Settings select
ASweepSnipeDuelGameMode, which reads those tags.

Layout: a 150 m x 50 m walled arena, point-symmetric so neither end has an advantage. Each spawn has a chest-high
wall in front of it; the middle has a central block, full-height side walls, chest-high cover and thin pillars to
sweep past, and a shallow slab on each side to bounce shots off.
"""

import unreal

MAP_PATH = "/Game/Maps/Duel"
CUBE = "/Engine/BasicShapes/Cube.Cube"
GRID_MATERIAL = "/Engine/EngineMaterials/WorldGridMaterial.WorldGridMaterial"
M = 100.0  # cm per metre
HALF_LENGTH = 75.0
HALF_WIDTH = 25.0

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


def mirrored(label, center_m, size_m, yaw=0.0, pitch=0.0):
    """A block and its copy rotated 180 degrees about the centre, so both ends match."""
    x, y, z = center_m
    block(f"{label}_A", (x, y, z), size_m, yaw, pitch)
    block(f"{label}_B", (-x, -y, z), size_m, yaw + 180.0, pitch)


# Floor and walls.
block("Floor", (0, 0, -0.5), (2 * HALF_LENGTH + 10, 2 * HALF_WIDTH + 10, 1))
block("WallNorth", (0, HALF_WIDTH + 0.5, 4), (2 * HALF_LENGTH + 2, 1, 8))
block("WallSouth", (0, -HALF_WIDTH - 0.5, 4), (2 * HALF_LENGTH + 2, 1, 8))
block("WallEndA", (-HALF_LENGTH - 0.5, 0, 4), (1, 2 * HALF_WIDTH + 2, 8))
block("WallEndB", (HALF_LENGTH + 0.5, 0, 4), (1, 2 * HALF_WIDTH + 2, 8))

# Spawn cover: a chest-high wall in front of each end, off to one side so the spawn isn't blind.
mirrored("SpawnCover", (-62, 4, 0.6), (1, 8, 1.2))

# Middle: a central block, full-height side walls and chest-high cover.
block("CentreBlock", (0, 0, 2), (6, 6, 4))
mirrored("SideWall", (-25, 12, 1.5), (8, 1, 3))
mirrored("LowCover", (-12, -16, 0.6), (4, 1, 1.2))
mirrored("LowCoverFar", (-45, -8, 0.6), (1, 5, 1.2))

# Thin pillars to sweep past.
for i, (x, y) in enumerate(((-38, 3), (-30, -6), (-18, 8))):
    mirrored(f"Pillar{i}", (x, y, 2), (0.5, 0.5, 4))

# Shallow slabs rising toward each end, to bounce shots off at a grazing angle.
mirrored("RicochetSlab", (-35, 19, 0.2), (16, 4, 0.4), pitch=4.0)

# Distance markers every 25 m.
for x in range(-50, 51, 25):
    block(f"Marker_{x}m", (x, 0, 0.02), (0.3, 2 * HALF_WIDTH, 0.04), folder="Markers")

# One start per duelist, at opposite ends, facing each other.
for slot, x, yaw in ((0, -70, 0.0), (1, 70, 180.0)):
    start = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(x * M, 0, 100), unreal.Rotator(0, 0, yaw))
    start.set_editor_property("player_start_tag", f"Slot{slot}")
    start.set_actor_label(f"PlayerStart_Slot{slot}")
    start.set_folder_path("Gameplay")

# Lighting.
sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 1000), unreal.Rotator(0, -40, -30))
sun.set_actor_label("Sun")
sun.get_component_by_class(unreal.DirectionalLightComponent).set_editor_property("atmosphere_sun_light", True)
sky = actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 1000))
sky.get_component_by_class(unreal.SkyLightComponent).set_editor_property("real_time_capture", True)
actors.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0))
actors.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0, 0, 0))
for a in (sun, sky):
    a.set_folder_path("Lighting")

# The duel rules for this map.
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
world.get_world_settings().set_editor_property("default_game_mode", unreal.load_class(None, "/Script/SweepSnipe.SweepSnipeDuelGameMode"))

level_editor.save_current_level()
RESULT = "Duel map built: " + MAP_PATH
unreal.log(RESULT)
RESULT

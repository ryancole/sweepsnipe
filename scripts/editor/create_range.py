"""Build the greybox shooting range map (/Game/Maps/Range) in the Unreal Editor.

Run inside the editor (Python). Re-running rebuilds the map from scratch; run place_grenade_pickups.py after it.
No logic is placed in the map: it holds
geometry, lights, a player start and ASweepSnipeDummy actors configured through their C++ properties.
Distances: 1 wu = 304.8 cm; the rifle's hitscan range is 80 wu (~244 m).
"""

import unreal

MAP_PATH = "/Game/Maps/Range"
CUBE = "/Engine/BasicShapes/Cube.Cube"
GRID_MATERIAL = "/Engine/EngineMaterials/WorldGridMaterial.WorldGridMaterial"
M = 100.0  # cm per metre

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
dummy_class = unreal.load_class(None, "/Script/SweepSnipe.SweepSnipeDummy")


def block(label, center_m, size_m, rotation=None, folder="Geometry"):
    """A greybox cube. center and size in metres; z of center is its middle."""
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*[c * M for c in center_m]), rotation or unreal.Rotator(0, 0, 0))
    comp = actor.static_mesh_component
    comp.set_static_mesh(cube_mesh)
    comp.set_material(0, grid)
    actor.set_actor_scale3d(unreal.Vector(*size_m))  # The cube is 1 m.
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    return actor


def dummy(label, x_m, y_m=0.0, strafe=False, strafe_m=4.0, crouched=False, shield=True, folder="Dummies"):
    actor = actors.spawn_actor_from_class(dummy_class, unreal.Vector(x_m * M, y_m * M, 92.0), unreal.Rotator(0, 0, 180))
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    actor.set_editor_property("strafe", strafe)
    actor.set_editor_property("strafe_distance", strafe_m * M)
    actor.set_editor_property("crouched", crouched)
    vitals = actor.get_component_by_class(unreal.load_class(None, "/Script/SweepSnipe.VitalsComponent"))
    vitals.set_editor_property("has_shield", shield)
    return actor


# Ground: 720 m long. Max range is 500 wu (~1.5 km); the floor covers the useful part.
block("Floor", (300, 0, -0.5), (720, 120, 1))

# Firing line and side walls.
block("FiringLine", (-2, 0, 0.5), (1, 20, 1))
block("WallLeft", (300, -60, 5), (720, 1, 10))
block("WallRight", (300, 60, 5), (720, 1, 10))

# Cover: chest-high walls a dummy can stand behind (head peeking), and posts to sweep past.
block("Cover_30m", (30, 8, 0.6), (1, 4, 1.2))
block("Cover_80m", (80, -10, 0.6), (1, 4, 1.2))
for i, x in enumerate((40, 60, 120)):
    block(f"Post_{x}m", (x, -4 + 8 * (i % 2), 2), (0.4, 0.4, 4))

# Ricochet ramp: a long shallow slab rising toward the shooter (bounce shots off it at a grazing angle).
block("RicochetSlab", (45, 25, 0.2), (40, 6, 0.4), unreal.Rotator(0, 3, 0))

# Distance markers every 50 m (thin bars across the floor).
for x in range(50, 701, 50):
    block(f"Marker_{x}m", (x, 0, 0.02), (0.3, 110, 0.04), folder="Markers")

# Hitscan range: 80 wu = 243.84 m. A red-ish taller bar marks where sweeping stops.
block("HitscanRange_80wu", (243.84, 0, 0.05), (0.6, 110, 0.1), folder="Markers")

# Dummies.
dummy("Dummy_10m", 10, y_m=3)  # Off the centre line, which stays clear to the 300 m dummy.
dummy("Dummy_25m", 25, y_m=-6)
dummy("Dummy_50m_Strafe", 50, y_m=15, strafe=True)
dummy("Dummy_30m_BehindCover", 31.5, y_m=8, crouched=False)
dummy("Dummy_100m", 100, y_m=-5)
dummy("Dummy_100m_Strafe", 100, y_m=20, strafe=True, strafe_m=6)
dummy("Dummy_150m_Crouched", 150, y_m=-3, crouched=True)
dummy("Dummy_200m_Strafe", 200, y_m=-15, strafe=True, strafe_m=8)
dummy("Dummy_240m", 240, y_m=10)
dummy("Dummy_300m_Projectile", 300, y_m=0)
dummy("Dummy_450m_Projectile", 450, y_m=-10)
# Penetration lane: three unshielded dummies in a line, one shot through all of them.
for i, x in enumerate((60, 63, 66)):
    dummy(f"Dummy_Pen_{i + 1}", x, y_m=-30, shield=False, folder="Dummies/Penetration")

# Player start at the firing line, facing down range (+X).
start = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-5 * M, 0, 100), unreal.Rotator(0, 0, 0))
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

level_editor.save_current_level()
RESULT = "Range map built: " + MAP_PATH
unreal.log(RESULT)

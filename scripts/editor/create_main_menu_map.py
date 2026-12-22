"""Build the main menu's backdrop level (/Game/Maps/MainMenu) in the Unreal Editor.

Run inside the editor (Python). Re-running rebuilds the map from scratch. No logic is placed in the map: it holds the
rifle on a dark floor, lights and a camera that activates itself for player 0, and its World Settings select
ASweepSnipeMenuGameMode, whose player controller shows the menu. The menu covers the left of the screen, so the rifle
sits to the right.
"""

import unreal

MAP_PATH = "/Game/Maps/MainMenu"
PLANE = "/Engine/BasicShapes/Plane.Plane"
RIFLE = "/Game/SweepSnipe/Weapons/SM_Rifle"
FLOOR_MATERIAL = "/Game/SweepSnipe/Weapons/M_RifleBody"

level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
    level_editor.load_level(MAP_PATH)
    for actor in actors.get_all_level_actors():
        actors.destroy_actor(actor)
else:
    level_editor.new_level(MAP_PATH, False)


def mesh(label, asset, location, rotation=unreal.Rotator(0, 0, 0), scale=1.0, material=None):
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, location, rotation)
    actor.static_mesh_component.set_static_mesh(unreal.load_asset(asset))
    if material:
        actor.static_mesh_component.set_material(0, unreal.load_asset(material))
    actor.set_actor_scale3d(unreal.Vector(scale, scale, scale))
    actor.set_actor_label(label)
    return actor


def rect_light(label, location, target, intensity, color, width, height):
    light = actors.spawn_actor_from_class(unreal.RectLight, location, unreal.MathLibrary.find_look_at_rotation(location, target))
    light.set_actor_label(label)
    light.set_folder_path("Lighting")
    comp = light.get_component_by_class(unreal.RectLightComponent)
    comp.set_mobility(unreal.ComponentMobility.MOVABLE)
    comp.set_editor_property("intensity_units", unreal.LightUnits.LUMENS)
    comp.set_editor_property("intensity", intensity)
    comp.set_editor_property("light_color", unreal.Color(r=color[0], g=color[1], b=color[2], a=255))
    comp.set_editor_property("source_width", width)
    comp.set_editor_property("source_height", height)
    comp.set_editor_property("attenuation_radius", 1500.0)


# The rifle (about 1.9 m, forward +X, origin at the grip), side on and turned a little toward the camera.
CENTRE = unreal.Vector(0, 0, 60)
mesh("Floor", PLANE, unreal.Vector(0, 0, 0), scale=60.0, material=FLOOR_MATERIAL)
mesh("Rifle", RIFLE, CENTRE, unreal.Rotator(0, 0, 205))

# A cool key from above, a blue rim from behind and a faint warm fill.
rect_light("Key", unreal.Vector(-60, 220, 300), CENTRE, 900.0, (205, 228, 255), 200, 60)
rect_light("Rim", unreal.Vector(-80, -260, 160), CENTRE, 450.0, (70, 170, 255), 240, 40)
rect_light("Fill", unreal.Vector(260, 260, 60), CENTRE, 120.0, (255, 205, 160), 100, 100)

camera = actors.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(-75, 290, 95), unreal.Rotator(0, -7, -90))
camera.set_actor_label("MenuCamera")
camera.set_editor_property("auto_activate_for_player", unreal.AutoReceiveInput.PLAYER0)
view = camera.camera_component
view.set_editor_property("field_of_view", 60.0)
view.set_editor_property("constrain_aspect_ratio", False)
# Fixed exposure: the scene is meant to be dark.
post = view.get_editor_property("post_process_settings")
post.set_editor_property("override_auto_exposure_method", True)
post.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL)
post.set_editor_property("override_auto_exposure_apply_physical_camera_exposure", True)
post.set_editor_property("auto_exposure_apply_physical_camera_exposure", False)
post.set_editor_property("override_auto_exposure_bias", True)
post.set_editor_property("auto_exposure_bias", -2.2)
view.set_editor_property("post_process_settings", post)

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
world.get_world_settings().set_editor_property("default_game_mode", unreal.load_class(None, "/Script/SweepSnipe.SweepSnipeMenuGameMode"))

level_editor.save_current_level()
RESULT = "Main menu map built: " + MAP_PATH
unreal.log(RESULT)
RESULT

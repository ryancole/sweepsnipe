"""Build the main menu's level (/Game/Maps/MainMenu) in the Unreal Editor.

Run inside the editor (Python). Re-running rebuilds the map from scratch. It holds nothing of its own: it always shows the
Farfield map, as a streaming level, so it follows that map's changes. Its World Settings select ASweepSnipeMenuGameMode,
whose player controller puts the menu on screen and starts the fight behind it (AMenuSkirmish). That fight's scenes are in
DefaultGame.ini and are placed by Farfield's coordinates, so look at them again after changing the map.
"""

import unreal

MAP_PATH = "/Game/Maps/MainMenu"
BACKDROP = "/Game/Maps/Farfield"

level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
    level_editor.load_level(MAP_PATH)
else:
    level_editor.new_level(MAP_PATH, False)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
for level in unreal.EditorLevelUtils.get_levels(world):
    if level.get_outer() != world:
        unreal.EditorLevelUtils.remove_level_from_world(level)
for actor in actors.get_all_level_actors():
    actors.destroy_actor(actor)

if not unreal.EditorLevelUtils.add_level_to_world(world, BACKDROP, unreal.LevelStreamingAlwaysLoaded):
    raise RuntimeError(f"Couldn't add {BACKDROP}")
level_editor.set_current_level_by_name("MainMenu")
world.get_world_settings().set_editor_property("default_game_mode", unreal.load_class(None, "/Script/SweepSnipe.SweepSnipeMenuGameMode"))

if not level_editor.save_current_level():
    raise RuntimeError(f"Couldn't save {MAP_PATH}")
RESULT = "Main menu map built: " + MAP_PATH
unreal.log(RESULT)
RESULT

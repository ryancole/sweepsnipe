"""Imports the main menu's music as /Game/SweepSnipe/Audio/S_MenuMusic, looping. Rerunning replaces it.

Make its file first, from monody's render: scripts/audio/loop_menu_music.py
"""
import os

import unreal

PACKAGE = "/Game/SweepSnipe/Audio"
NAME = "S_MenuMusic"
SOURCE = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "Music", f"{NAME}.wav")

if not os.path.exists(SOURCE):
    raise RuntimeError(f"{SOURCE} isn't there. Run scripts/audio/loop_menu_music.py first")

task = unreal.AssetImportTask()
task.set_editor_property("filename", SOURCE)
task.set_editor_property("destination_path", PACKAGE)
task.set_editor_property("destination_name", NAME)
task.set_editor_property("replace_existing", True)
task.set_editor_property("automated", True)
task.set_editor_property("save", False)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

imported = list(task.get_editor_property("imported_object_paths"))
sound = unreal.load_asset(imported[0]) if imported else None
if sound is None:
    raise RuntimeError(f"Couldn't import {SOURCE}")
# Compressed and streamed, unlike the short effects: it's long.
sound.set_editor_property("looping", True)
if not unreal.EditorAssetLibrary.save_loaded_asset(sound, only_if_is_dirty=False):
    raise RuntimeError(f"Couldn't save {PACKAGE}/{NAME}")

RESULT = f"MENU MUSIC READY: {PACKAGE}/{NAME}, {sound.get_editor_property('duration'):.1f} s"
unreal.log(RESULT)

"""Imports the match cues as /Game/SweepSnipe/Audio/S_Cue*. Rerunning replaces them.

Make their files first, from monody's render: scripts/audio/cut_match_cues.py
"""
import glob
import os

import unreal

PACKAGE = "/Game/SweepSnipe/Audio"
SOURCE = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "Music")

files = sorted(glob.glob(os.path.join(SOURCE, "S_Cue*.wav")))
if not files:
    raise RuntimeError(f"No cues in {SOURCE}. Run scripts/audio/cut_match_cues.py first")

tasks = []
for path in files:
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", PACKAGE)
    task.set_editor_property("destination_name", os.path.splitext(os.path.basename(path))[0])
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", False)
    tasks.append(task)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

for task in tasks:
    name = task.get_editor_property("destination_name")
    imported = list(task.get_editor_property("imported_object_paths"))
    sound = unreal.load_asset(imported[0]) if imported else None
    if sound is None:
        raise RuntimeError(f"Couldn't import {name}")
    sound.set_editor_property("looping", False)
    # So the announcer turns it down. import_announcer.py makes the class, and gives it to the cues there are by then.
    if unreal.EditorAssetLibrary.does_asset_exist(f"{PACKAGE}/SCL_MatchMusic"):
        sound.set_editor_property("sound_class_object", unreal.load_asset(f"{PACKAGE}/SCL_MatchMusic"))
    # The countdown's last beat is the start of play, so a cue can't wait to be streamed in.
    sound.set_editor_property("loading_behavior", unreal.SoundWaveLoadingBehavior.RETAIN_ON_LOAD)
    if not unreal.EditorAssetLibrary.save_loaded_asset(sound, only_if_is_dirty=False):
        raise RuntimeError(f"Couldn't save {PACKAGE}/{name}")

unreal.log(f"MATCH CUES READY: {len(tasks)} in {PACKAGE}")

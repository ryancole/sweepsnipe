"""Imports the maps' ambience into /Game/SweepSnipe/Audio. Rerunning replaces it.

Make the files first: scripts/audio/make_ambience.py. To import some only, set ONLY to a pattern such as S_Ropeway*.
"""
import glob
import os

import unreal

PACKAGE = "/Game/SweepSnipe/Audio"
SOURCE = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "Ambience")
M = 100.0

files = sorted(glob.glob(os.path.join(SOURCE, globals().get("ONLY", "S_*") + ".wav")))
if not files:
    raise RuntimeError(f"Nothing in {SOURCE}. Run scripts/audio/make_ambience.py first")


def make_attenuation(name, inner_radius, falloff_distance, far_hz):
    """Full volume within inner_radius, then fading to nothing over falloff_distance, and dulled on the way."""
    path = f"{PACKAGE}/{name}"
    # Update in place when it exists: the sounds reference it.
    asset = unreal.load_asset(f"{path}.{name}") if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if asset is None:
        asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, PACKAGE, unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
    settings = asset.get_editor_property("attenuation")
    for key, value in (("attenuate", True), ("spatialize", True), ("falloff_distance", falloff_distance),
                       ("attenuation_shape_extents", unreal.Vector(inner_radius, 0.0, 0.0)), ("bAttenuateWithLPF", True),
                       ("bEnableLogFrequencyScaling", True), ("LPFRadiusMin", inner_radius), ("LPFRadiusMax", inner_radius + falloff_distance),
                       ("LPFFrequencyAtMin", 20000.0), ("LPFFrequencyAtMax", far_hz)):
        settings.set_editor_property(key, value)
    asset.set_editor_property("attenuation", settings)
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"Couldn't save {path}")
    return asset


# What a place always sounds like is for whoever is near it; the one-off sounds of big things carry.
near = make_attenuation("SA_AmbienceNear", 3 * M, 25 * M, 4000.0)
far = make_attenuation("SA_AmbienceFar", 6 * M, 80 * M, 2000.0)

# Not ambience, though it's made with it: what a vent does to a player is heard at once, so it's kept in memory and
# uncompressed, as in import_effects.py. The rest is streamed.
EFFECTS = ("S_VentThrow",)

LOOPS = ("Bed", "Larch", "Dish", "Hum", "Water", "Lamp", "Rope", "Wheel", "Falls", "Vent")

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
    loops = name.endswith(LOOPS)
    sound.set_editor_property("looping", loops)
    if not name.endswith("Bed"):
        sound.set_editor_property("attenuation_settings", near if loops else far)
    # The first to go when there are too many sounds, but a loop comes back, and also when you walk up to it.
    sound.set_editor_property("priority", 0.1)
    if loops:
        sound.set_editor_property("virtualization_mode", unreal.VirtualizationMode.RESTART)
    if name in EFFECTS:
        sound.set_editor_property("loading_behavior", unreal.SoundWaveLoadingBehavior.FORCE_INLINE)
        sound.set_editor_property("sound_asset_compression_type", unreal.SoundAssetCompressionType.PCM)
    if not unreal.EditorAssetLibrary.save_loaded_asset(sound, only_if_is_dirty=False):
        raise RuntimeError(f"Couldn't save {PACKAGE}/{name}")

unreal.log(f"AMBIENCE READY: {len(tasks)} sounds in {PACKAGE}")

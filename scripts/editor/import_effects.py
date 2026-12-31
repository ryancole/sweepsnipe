"""Imports the sound effects picked from monody's versions, over the placeholders of the same name in /Game/SweepSnipe/Audio.
Rerunning replaces them.
Arguments, if any, are the names of the only sounds to import (S_GrenadeThrow ...).

They're made in monody out of the recordings scripts/audio/make_effect_candidates.py makes, and synths. Make their files first, from
monody's render, in src/SweepSnipe/Saved:
    uv run --script scripts/audio/cut_effects.py <render.wav> src/SweepSnipe/Saved/EffectMonody
"""
import os
import shutil
import sys

import unreal

PACKAGE = "/Game/SweepSnipe/Audio"
SAVED = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
SOURCE = os.path.join(SAVED, "EffectMonody")
PICKED = os.path.join(SOURCE, "Picked")

# By sound: the version picked, and how far it carries. Those with a number are variations, which the game steps through.
# create_placeholder_audio.py makes the attenuations, and leaves these sounds alone.
PICKS = {
    "S_ShieldBreak": (1, "SA_Impact"),
    "S_Headshot": (1, "SA_Impact"),
    "S_RifleReload": (1, "SA_Footstep"),
    "S_ShieldHit1": (1, "SA_Impact"),
    "S_ShieldHit2": (3, "SA_Impact"),
    "S_ShieldHit3": (4, "SA_Impact"),
    "S_ShieldHit4": (5, "SA_Impact"),
    "S_BodyHit": (1, "SA_Impact"),
    "S_ShieldRecharge": (1, "SA_Impact"),
    "S_LowShieldBeep": (1, "SA_Impact"),
    "S_RifleCycle1": (1, "SA_Impact"),
    "S_RifleCycle2": (3, "SA_Impact"),
    "S_RifleCycle3": (4, "SA_Impact"),
    "S_RifleCycle4": (5, "SA_Impact"),
    "S_GrenadeThrow": (2, "SA_Impact"),
    "S_GrenadeBounce": (1, "SA_Impact"),
    "S_GrenadeStick": (2, "SA_Impact"),
    "S_GrenadeFuse": (2, "SA_Impact"),
    "S_GrenadeExplosion": (2, "SA_Report"),
    "S_GrenadePickup": (2, "SA_Impact"),
    "S_WorldImpact1": (1, "SA_Impact"),
    "S_WorldImpact2": (3, "SA_Impact"),
    "S_WorldImpact3": (4, "SA_Impact"),
    "S_WorldImpact4": (5, "SA_Impact"),
    "S_Ricochet": (2, "SA_Impact"),
    "S_NearMiss": (1, "SA_Impact"),
    "S_MeleeSwing": (2, "SA_Impact"),
    "S_MeleeHit": (1, "SA_Impact"),
    "S_RifleDryFire": (2, "SA_Impact"),
    "S_WeaponSwitch": (2, "SA_Footstep"),
    "S_LauncherPickup": (2, "SA_Impact"),
    "S_DeathCry1": (1, "SA_Impact"),
    "S_DeathCry2": (2, "SA_Impact"),
    "S_DeathCry3": (3, "SA_Impact"),
    "S_DeathCry4": (4, "SA_Impact"),
    "S_DeathCry5": (5, "SA_Impact"),
    "S_DeathCry6": (6, "SA_Impact"),
    "S_FallScream1": (1, "SA_Impact"),
    "S_FallScream2": (2, "SA_Impact"),
    "S_FallScream3": (3, "SA_Impact"),
    "S_LobbyJoin": (2, "SA_Impact"),
    "S_LobbyReady": (2, "SA_Impact"),
}

os.makedirs(PICKED, exist_ok=True)
tasks = []
for name, (version, _) in PICKS.items():
    if len(sys.argv) > 1 and name not in sys.argv[1:]:
        continue
    # An asset remembers the file it came from, so give it one with its own name.
    path = shutil.copyfile(os.path.join(SOURCE, f"{name.rstrip('0123456789')}_{version}.wav"), os.path.join(PICKED, f"{name}.wav"))
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", PACKAGE)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", False)
    tasks.append(task)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

for task in tasks:
    name = task.get_editor_property("destination_name")
    imported = list(task.get_editor_property("imported_object_paths"))
    sound = unreal.load_asset(imported[0]) if imported else None
    attenuation = unreal.load_asset(f"{PACKAGE}/{PICKS[name][1]}")
    if sound is None or attenuation is None:
        raise RuntimeError(f"Couldn't import {name}")
    sound.set_editor_property("attenuation_settings", attenuation)
    sound.set_editor_property("looping", False)
    # So the announcer turns it down. import_announcer.py makes the class.
    if attenuation.get_name() == "SA_Report" and unreal.EditorAssetLibrary.does_asset_exist(f"{PACKAGE}/SCL_Gunfire"):
        sound.set_editor_property("sound_class_object", unreal.load_asset(f"{PACKAGE}/SCL_Gunfire"))
    # As for the placeholders: in memory and uncompressed, so the first play has nothing to load or decode.
    sound.set_editor_property("loading_behavior", unreal.SoundWaveLoadingBehavior.FORCE_INLINE)
    sound.set_editor_property("sound_asset_compression_type", unreal.SoundAssetCompressionType.PCM)
    if not unreal.EditorAssetLibrary.save_loaded_asset(sound, only_if_is_dirty=False):
        raise RuntimeError(f"Couldn't save {PACKAGE}/{name}")
    unreal.log(f"EFFECT READY: {name}, {sound.get_editor_property('duration'):.2f} s, {attenuation.get_name()}")

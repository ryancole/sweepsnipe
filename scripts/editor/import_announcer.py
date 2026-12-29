"""Imports the announcer's lines as /Game/SweepSnipe/Audio/S_Announcer*. Rerunning replaces them.

Takes S_Announcer<Announcement><take>.wav from Saved/Announcer, in stereo: a voice's, from scripts/audio/master_announcer.py, or the
stand-ins of scripts/audio/make_announcer_placeholders.py.

Also makes what the engine needs to play them well:
- SC_Announcer, their concurrency: one line at a time, and the most special of those that come together.
- SCL_Announcer, their class, which turns the match cues (SCL_MatchMusic) and gunfire (SCL_Gunfire) down with SMX_Announcer
  while a line plays. Not footsteps or anything else that gives a player away.
"""
import glob
import os
import re

import unreal

PACKAGE = "/Game/SweepSnipe/Audio"
SOURCE = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "Announcer")
# As in EAnnouncement: from the least special to the most. The sounds' priorities follow it.
ANNOUNCEMENTS = ["Stuck", "Headshot", "RocketKill", "LongShot", "NoScope", "Backstab", "StuckKill", "Streak", "Duel", "MatchPoint"]
# Of the match cues while a line plays.
MUSIC_VOLUME = 0.5
# Of shots and explosions, whose tails are still loud when it starts. They're heard before it, at full volume.
GUNFIRE_VOLUME = 0.4
GUNFIRE = ["S_RifleReport1", "S_RifleReport2", "S_RifleReport3", "S_RifleReport4", "S_LauncherFire", "S_GrenadeExplosion", "S_RocketExplosion"]

library = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def get_asset(name, asset_class, factory):
    path = f"{PACKAGE}/{name}"
    asset = unreal.load_asset(path) if library.does_asset_exist(path) else tools.create_asset(name, PACKAGE, asset_class, factory)
    if asset is None:
        raise RuntimeError(f"Couldn't make {path}")
    return asset


def save(asset):
    if not library.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"Couldn't save {asset.get_path_name()}")


files = sorted(glob.glob(os.path.join(SOURCE, "S_Announcer*.wav")))
if not files:
    raise RuntimeError(f"No lines in {SOURCE}. Run scripts/audio/make_announcer_placeholders.py first")

concurrency = get_asset("SC_Announcer", unreal.SoundConcurrency, unreal.SoundConcurrencyFactory())
rules = concurrency.get_editor_property("concurrency")
rules.set_editor_property("enable_max_count_platform_scaling", False)  # New ones have a count per platform instead.
rules.set_editor_property("max_count", 1)
rules.set_editor_property("resolution_rule", unreal.MaxConcurrentResolutionRule.STOP_LOWEST_PRIORITY_THEN_PREVENT_NEW)
rules.set_editor_property("voice_steal_release_time", 0.05)
concurrency.set_editor_property("concurrency", rules)
save(concurrency)

music = get_asset("SCL_MatchMusic", unreal.SoundClass, unreal.SoundClassFactory())
save(music)
gunfire = get_asset("SCL_Gunfire", unreal.SoundClass, unreal.SoundClassFactory())
save(gunfire)

mix = get_asset("SMX_Announcer", unreal.SoundMix, unreal.SoundMixFactory())
adjusters = []
for sound_class, volume in ((music, MUSIC_VOLUME), (gunfire, GUNFIRE_VOLUME)):
    quieter = unreal.SoundClassAdjuster()
    quieter.set_editor_property("sound_class_object", sound_class)
    quieter.set_editor_property("volume_adjuster", volume)
    adjusters.append(quieter)
mix.set_editor_property("sound_class_effects", adjusters)
mix.set_editor_property("fade_in_time", 0.1)
mix.set_editor_property("fade_out_time", 0.5)
mix.set_editor_property("duration", -1.0)
save(mix)

voice = get_asset("SCL_Announcer", unreal.SoundClass, unreal.SoundClassFactory())
passive = unreal.PassiveSoundMixModifier()
passive.set_editor_property("sound_mix", mix)
voice.set_editor_property("passive_sound_mix_modifiers", [passive])
save(voice)

CUES = ["S_CueCountdown", "S_CueMatchPoint", "S_CueVictory", "S_CueDefeat"]
for name, sound_class in [(name, music) for name in CUES] + [(name, gunfire) for name in GUNFIRE]:
    sound = unreal.load_asset(f"{PACKAGE}/{name}")
    if sound.get_editor_property("sound_class_object") != sound_class:
        sound.set_editor_property("sound_class_object", sound_class)
        save(sound)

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
tools.import_asset_tasks(tasks)

for task in tasks:
    name = str(task.get_editor_property("destination_name"))
    match = re.fullmatch(r"S_Announcer([A-Za-z]+)\d+", name)
    if not match or match[1] not in ANNOUNCEMENTS:
        raise RuntimeError(f"{name} isn't one of the announcer's lines")
    imported = list(task.get_editor_property("imported_object_paths"))
    sound = unreal.load_asset(imported[0]) if imported else None
    if sound is None:
        raise RuntimeError(f"Couldn't import {name}")
    sound.set_editor_property("looping", False)
    sound.set_editor_property("sound_class_object", voice)
    sound.set_editor_property("concurrency_set", {concurrency})
    sound.set_editor_property("priority", 10.0 + ANNOUNCEMENTS.index(match[1]))
    # As the other combat sounds: a line has to come right with the kill.
    sound.set_editor_property("loading_behavior", unreal.SoundWaveLoadingBehavior.FORCE_INLINE)
    save(sound)

unreal.log(f"ANNOUNCER READY: {len(tasks)} lines in {PACKAGE}")

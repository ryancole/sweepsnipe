"""Makes every sound that comes from a place ask for the binaural plugin: sets it on the attenuations (SA_*) in
/Game/SweepSnipe/Audio.

They only get it if the player wants it (UPlayerSettings::ApplyBinaural). Without that, or without the plugin, the engine pans
them. The scripts that make the attenuations leave this alone. Run it after one makes a new attenuation. Voices have the same
in C++ (SweepSnipe::Voice::MakeAttenuation).
"""
import unreal

PACKAGE = "/Game/SweepSnipe/Audio"

count = 0
for path in unreal.EditorAssetLibrary.list_assets(PACKAGE, recursive=False):
    asset = unreal.load_asset(path)
    if not isinstance(asset, unreal.SoundAttenuation):
        continue
    settings = asset.get_editor_property("attenuation")
    settings.set_editor_property("SpatializationAlgorithm", unreal.SoundSpatializationAlgorithm.SPATIALIZATION_HRTF)
    asset.set_editor_property("attenuation", settings)
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"Couldn't save {path}")
    count += 1
if not count:
    raise RuntimeError(f"No attenuations in {PACKAGE}")

unreal.log(f"BINAURAL READY: {count} attenuations in {PACKAGE}")

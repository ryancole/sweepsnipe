"""Makes walls muffle every sound that comes from a place: sets it on the attenuations (SA_*) in /Game/SweepSnipe/Audio.

The scripts that make those leave these settings alone. Run this after one makes a new attenuation. Voices have the same
in C++ (SweepSnipe::Voice::MakeAttenuation).
"""
import unreal

PACKAGE = "/Game/SweepSnipe/Audio"
# Dull, but a footstep 12 m off behind a wall is still at least 8 dB above every map's ambience in its plainest octave.
LOW_PASS_HZ = 1500.0
VOLUME = 0.7
SECONDS = 0.15  # To change as someone comes round a corner.

count = 0
for path in unreal.EditorAssetLibrary.list_assets(PACKAGE, recursive=False):
    asset = unreal.load_asset(path)
    if not isinstance(asset, unreal.SoundAttenuation):
        continue
    settings = asset.get_editor_property("attenuation")
    # The world blocks Visibility. Players, corpses, pickups and casings don't.
    for key, value in (("bEnableOcclusion", True), ("OcclusionTraceChannel", unreal.CollisionChannel.ECC_VISIBILITY),
                       ("OcclusionLowPassFilterFrequency", LOW_PASS_HZ), ("OcclusionVolumeAttenuation", VOLUME),
                       ("OcclusionInterpolationTime", SECONDS)):
        settings.set_editor_property(key, value)
    asset.set_editor_property("attenuation", settings)
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"Couldn't save {path}")
    count += 1
if not count:
    raise RuntimeError(f"No attenuations in {PACKAGE}")

unreal.log(f"OCCLUSION READY: {count} attenuations in {PACKAGE}")

"""Sets how much of each kind of sound goes to the map's reverb, on the attenuations (SA_*) and the class of gunfire in
/Game/SweepSnipe/Audio.

What the reverb is like is each map's (FPlayableMap::Reverb). The scripts that make those assets leave this alone. Run it
after one makes a new attenuation. Voices have theirs in C++ (SweepSnipe::Voice::MakeAttenuation).
"""
import unreal

PACKAGE = "/Game/SweepSnipe/Audio"
GUNFIRE = 1.0
SENDS = {
    "SA_Report": GUNFIRE,
    "SA_Impact": 0.5,
    "SA_Casing": 0.3,
    "SA_Footstep": 0.15,  # Little: where a step comes from has to stay plain.
    # The ambience was made with the sound of its place in it.
    "SA_AmbienceNear": 0.0,
    "SA_AmbienceFar": 0.0,
}


def save(asset):
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"Couldn't save {asset.get_path_name()}")


found = []
for path in unreal.EditorAssetLibrary.list_assets(PACKAGE, recursive=False):
    asset = unreal.load_asset(path)
    if not isinstance(asset, unreal.SoundAttenuation):
        continue
    found.append(asset.get_name())
    if asset.get_name() not in SENDS:
        raise RuntimeError(f"Say in SENDS how much of {asset.get_name()} goes to the reverb")
    settings = asset.get_editor_property("attenuation")
    for key, value in (("bEnableReverbSend", True), ("ReverbSendMethod", unreal.ReverbSendMethod.MANUAL),
                       ("ManualReverbSendLevel", SENDS[asset.get_name()])):
        settings.set_editor_property(key, value)
    asset.set_editor_property("attenuation", settings)
    save(asset)
if set(found) != set(SENDS):
    raise RuntimeError(f"Missing: {set(SENDS) - set(found)}")

# A player's own shots play in 2D, without an attenuation.
gunfire = unreal.load_asset(f"{PACKAGE}/SCL_Gunfire")
properties = gunfire.get_editor_property("properties")
properties.set_editor_property("Default2DReverbSendAmount", GUNFIRE)
gunfire.set_editor_property("properties", properties)
save(gunfire)

unreal.log(f"REVERB SENDS READY: {len(found)} attenuations and SCL_Gunfire in {PACKAGE}")

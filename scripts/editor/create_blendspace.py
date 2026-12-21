"""Create /Game/SweepSnipe/Animation/BS_Rifle_Move: a 2D blend space (direction, speed) of the mannequin rifle
walk/jog animations, played by UBodyAnimationComponent from C++. A blend space is data, not logic.
Run inside the editor (Python). Re-running rebuilds the samples.
"""

import unreal

FOLDER = "/Game/SweepSnipe/Animation"
NAME = "BS_Rifle_Move"
ANIMS = "/Game/Characters/Mannequins/Anims/Rifle"
SKELETON = "/Game/Characters/Mannequins/Meshes/SK_Mannequin.SK_Mannequin"

WALK_SPEED = 250.0
JOG_SPEED = 600.0  # CharacterMovement default MaxWalkSpeed.
DIRECTIONS = {
    "Fwd": 0.0, "Fwd_Right": 45.0, "Right": 90.0, "Bwd_Right": 135.0,
    "Bwd": 180.0, "Bwd_Left": -135.0, "Left": -90.0, "Fwd_Left": -45.0,
}

path = f"{FOLDER}/{NAME}"
blend_space = unreal.load_asset(path)
if blend_space is None:
    factory = unreal.BlendSpaceFactoryNew()
    factory.set_editor_property("target_skeleton", unreal.load_asset(SKELETON))
    blend_space = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, FOLDER, unreal.BlendSpace, factory)

controller = blend_space.get_controller()
controller.open_bracket(unreal.Text("Build rifle move blend space"))
controller.clear_samples()


def axis(name, lo, hi, grid, wrap=False):
    p = unreal.BlendParameter()
    p.set_editor_property("display_name", name)
    p.set_editor_property("min", lo)
    p.set_editor_property("max", hi)
    p.set_editor_property("grid_num", grid)
    p.set_editor_property("wrap_input", wrap)
    return p


controller.set_axis_parameter(0, axis("Direction", -180.0, 180.0, 8, True))
controller.set_axis_parameter(1, axis("Speed", 0.0, JOG_SPEED, 12))

idle = unreal.load_asset(f"{ANIMS}/MF_Rifle_Idle_ADS")
for d in (-180.0, -90.0, 0.0, 90.0, 180.0):
    controller.add_animation_sample(idle, unreal.Vector(d, 0.0, 0.0))

for gait, speed in (("Walk", WALK_SPEED), ("Jog", JOG_SPEED)):
    for suffix, direction in DIRECTIONS.items():
        anim = unreal.load_asset(f"{ANIMS}/{gait}/MF_Rifle_{gait}_{suffix}")
        controller.add_animation_sample(anim, unreal.Vector(direction, speed, 0.0))
        if suffix == "Bwd":
            controller.add_animation_sample(anim, unreal.Vector(-180.0, speed, 0.0))

controller.close_bracket()
unreal.EditorAssetLibrary.save_loaded_asset(blend_space)
RESULT = f"{path}: {len(blend_space.get_editor_property('sample_data'))} samples"
unreal.log(RESULT)

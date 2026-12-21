"""Sets up crouch animation for the mannequin, played by UBodyAnimationComponent from C++.

The crouch animations are Epic's, copied from the engine's MoverExamples plugin
(Engine/Plugins/Experimental/MoverExamples/Content/Characters/Mannequins/Animations/Manny) into
/Game/Characters/Mannequins/Anims/Crouch. As copied, they reference that plugin's copy of the mannequin. To fix that
after copying them (again), start the editor with these lines temporarily added to Config/DefaultEngine.ini, run this
script, which resaves the animations against our skeleton, then remove the lines:

    [CoreRedirects]
    +PackageRedirects=(OldName="/MoverExamples/Characters/Mannequins/Meshes/",NewName="/Game/Characters/Mannequins/Meshes/",MatchSubstring=true)
    +PackageRedirects=(OldName="/MoverExamples/Characters/Mannequins/Animations/Manny/",NewName="/Game/Characters/Mannequins/Anims/Crouch/",MatchSubstring=true)

The animations in the repository are already resaved, so this is only needed to rebuild the blend space or recopy.

Then it builds /Game/SweepSnipe/Animation/BS_Rifle_Crouch_Move, a 2D blend space (direction, speed) on the same axes
as BS_Rifle_Move. Rerunning rebuilds it.
"""
import unreal

CROUCH = "/Game/Characters/Mannequins/Anims/Crouch"
FOLDER = "/Game/SweepSnipe/Animation"
NAME = "BS_Rifle_Crouch_Move"
SKELETON = "/Game/Characters/Mannequins/Meshes/SK_Mannequin.SK_Mannequin"
CROUCH_SPEED = 300.0  # CharacterMovement default MaxWalkSpeedCrouched.
WALKS = {"Fwd": 0.0, "Right": 90.0, "Bwd": 180.0, "Left": -90.0}

skeleton = unreal.load_asset(SKELETON)
report = []

anims = {}
for name in ["Idle", "Entry", "Exit"] + [f"Walk_{d}" for d in WALKS]:
    path = f"{CROUCH}/MM_Unarmed_Crouch_{name}"
    anim = unreal.load_asset(path)
    if anim is None:
        raise RuntimeError(f"Missing {path}: copy it from the MoverExamples plugin first")
    anim_skeleton = anim.get_editor_property("skeleton")
    if anim_skeleton != skeleton:
        raise RuntimeError(f"{path} uses {anim_skeleton.get_path_name() if anim_skeleton else None}, not our mannequin; "
                           "start the editor with the [CoreRedirects] in DefaultEngine.ini")
    unreal.EditorAssetLibrary.save_loaded_asset(anim, only_if_is_dirty=False)
    anims[name] = anim
    report.append(f"{name} {anim.get_editor_property('sequence_length'):.2f}s")

path = f"{FOLDER}/{NAME}"
blend_space = unreal.load_asset(path)
if blend_space is None:
    factory = unreal.BlendSpaceFactoryNew()
    factory.set_editor_property("target_skeleton", skeleton)
    blend_space = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, FOLDER, unreal.BlendSpace, factory)

controller = blend_space.get_controller()
controller.open_bracket(unreal.Text("Build rifle crouch move blend space"))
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
controller.set_axis_parameter(1, axis("Speed", 0.0, CROUCH_SPEED, 6))
for d in (-180.0, -90.0, 0.0, 90.0, 180.0):
    controller.add_animation_sample(anims["Idle"], unreal.Vector(d, 0.0, 0.0))
for suffix, direction in WALKS.items():
    controller.add_animation_sample(anims[f"Walk_{suffix}"], unreal.Vector(direction, CROUCH_SPEED, 0.0))
    if suffix == "Bwd":
        controller.add_animation_sample(anims[f"Walk_{suffix}"], unreal.Vector(-180.0, CROUCH_SPEED, 0.0))
controller.close_bracket()
unreal.EditorAssetLibrary.save_loaded_asset(blend_space)

RESULT = f"{path}: {len(blend_space.get_editor_property('sample_data'))} samples; " + ", ".join(report)
RESULT
